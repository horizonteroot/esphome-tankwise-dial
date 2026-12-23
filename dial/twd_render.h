// TankWise Dial: draws everything that is not text into a 240x240 RGB565 buffer.
//
// The water (hot above, cold below, a moving wave between them), the rings and the boot logo.
// Plain C++ with no ESPHome or LVGL dependency: the same pixels on the device, in the SDL
// preview and in the tests. update() redraws only what changed and reports those rectangles,
// so a still screen with moving water only costs the strip around the wave.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "twd_core.h"

namespace twd {

struct Rect { int x0, y0, x1, y1; };  // inclusive

class Renderer {
 public:
  static const int W = 240, H = 240;

  // buffer: W x H pixels, stride in pixels. swap_bytes: store each pixel big-endian.
  void begin(uint16_t *buffer, int stride, bool swap_bytes = false) {
    buf_ = buffer;
    stride_ = stride;
    swap_ = swap_bytes;
    vignette_.resize(2 * 120 * 120 + 1);
    for (size_t d2 = 0; d2 < vignette_.size(); d2++) {
      float d = std::sqrt((float) d2) / 120.0f;
      float a = d <= 0.62f ? 0.0f : std::min(1.0f, (d - 0.62f) / 0.38f) * 0.62f;
      vignette_[d2] = (uint8_t) std::lround(a * 255.0f);
    }
    for (int y = 0; y < H; y++) {
      float t = y / 240.0f;
      hot_[y] = t < 0.55f ? lerp_(0x8E1F08, 0xB93A0C, t / 0.55f) : lerp_(0xB93A0C, 0xCB4A0C, (t - 0.55f) / 0.45f);
    }
    first_ = true;
  }

  // Simpler water for slow hardware: 0 = two waves, 1 = one wave, 2 = flat line.
  void set_simple(int level) { simple_ = level; }

  // Draws the scene at time now_ms. Returns how many rectangles were redrawn (0 = nothing).
  int update(const Scene &scene, uint32_t now_ms, Rect *out, int max_rects) {
    nrects_ = 0;
    out_ = out;
    max_ = max_rects;
    Scene still;
    memcpy((void *) &still, (const void *) &scene, sizeof(Scene));
    still.level = 0;
    still.count_frac = 0;
    bool full = first_ || memcmp((const void *) &still, (const void *) &still_, sizeof(Scene)) != 0;
    float target_y = scene.level * 240.0f;
    if (first_ || !scene.water) level_y_ = target_y;
    float old_y = level_y_;
    if (!first_) {
      float dt = (float) (now_ms - now_) / 1000.0f;
      float diff = target_y - level_y_;
      level_y_ = std::fabs(diff) < 0.3f ? target_y : level_y_ + diff * (1.0f - std::exp(-dt / 0.16f));
    }
    uint32_t prev = now_;
    memcpy((void *) &scene_, (const void *) &scene, sizeof(Scene));
    memcpy((void *) &still_, (const void *) &still, sizeof(Scene));
    now_ = now_ms;
    t_ = (float) (now_ms % 3600000u) / 1000.0f;
    if (scene.water) waves_();
    if (full) {
      add_(0, 0, W - 1, H - 1);
    } else {
      float t_prev = (float) (prev % 3600000u) / 1000.0f;
      if (scene.water) {
        float lo = std::min(old_y, level_y_), hi = std::max(old_y, level_y_);
        // A moving level also moves the cold gradient below it.
        add_(0, (int) lo - 13, W - 1, hi - lo > 0.01f ? H - 1 : (int) hi + 8);
      }
      if (scene.heating)
        for (int i = 0; i < 6; i++) {
          bubble_box_(i, t_prev);
          bubble_box_(i, t_);
        }
      if (scene.drops)
        for (int i = 0; i < 4; i++) {
          drop_box_(i, t_prev);
          drop_box_(i, t_);
        }
      if (scene.count || scene.alert || scene.boot) ring_boxes_(104.0f);
      if (scene.sun && now_ms / 100 != prev / 100) ring_boxes_(95.0f);
      if (scene.boot) add_(80, 74, 154, 104);
    }
    merge_();
    for (int i = 0; i < nrects_; i++) draw_(out_[i]);
    first_ = false;
    return nrects_;
  }

  float level_y() const { return level_y_; }

 protected:
  struct C { uint8_t r, g, b; };

  static C rgb_(uint32_t c) { return {(uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c}; }
  static C lerp_(uint32_t a, uint32_t b, float t) {
    C x = rgb_(a), y = rgb_(b);
    t = std::max(0.0f, std::min(1.0f, t));
    return {(uint8_t) (x.r + (y.r - x.r) * t), (uint8_t) (x.g + (y.g - x.g) * t), (uint8_t) (x.b + (y.b - x.b) * t)};
  }
  // alpha: 0..256
  static C mix_(C a, C b, int alpha) {
    return {(uint8_t) (a.r + (((int) b.r - a.r) * alpha >> 8)), (uint8_t) (a.g + (((int) b.g - a.g) * alpha >> 8)),
            (uint8_t) (a.b + (((int) b.b - a.b) * alpha >> 8))};
  }
  uint16_t pack_(C c) const {
    uint16_t v = (uint16_t) (((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
    return swap_ ? (uint16_t) ((v << 8) | (v >> 8)) : v;
  }
  // Ordered dithering hides the steps of RGB565 in the smooth gradients of the water.
  uint16_t dither_(C c, int x, int y, bool gray) const {
    static const int8_t BAYER[4][4] = {{-8, 0, -6, 2}, {4, -4, 6, -2}, {-5, 3, -7, 1}, {7, -1, 5, -3}};
    int d = BAYER[y & 3][x & 3];
    int r = std::max(0, std::min(255, c.r + d / 2)), g = std::max(0, std::min(255, c.g + d / 4)),
        b = std::max(0, std::min(255, c.b + d / 2));
    if (gray) g = r;  // same 5 bits on the three channels, or grey turns greenish
    return pack_({(uint8_t) r, (uint8_t) g, (uint8_t) b});
  }
  C unpack_(uint16_t v) const {
    if (swap_) v = (uint16_t) ((v << 8) | (v >> 8));
    return {(uint8_t) ((v >> 8) & 0xF8), (uint8_t) ((v >> 3) & 0xFC), (uint8_t) ((v << 3) & 0xF8)};
  }
  uint16_t &px_(int x, int y) { return buf_[y * stride_ + x]; }
  void blend_(int x, int y, C c, float coverage) {
    if (coverage <= 0.0f) return;
    int a = coverage >= 1.0f ? 256 : (int) (coverage * 256.0f);
    uint16_t &p = px_(x, y);
    p = pack_(mix_(unpack_(p), c, a));
  }

  // ---------- dirty rectangles ----------

  void add_(int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(W - 1, x1);
    y1 = std::min(H - 1, y1);
    if (x0 > x1 || y0 > y1) return;
    if (nrects_ >= max_) {  // out of room: grow the last one
      Rect &r = out_[nrects_ - 1];
      r = {std::min(r.x0, x0), std::min(r.y0, y0), std::max(r.x1, x1), std::max(r.y1, y1)};
      return;
    }
    out_[nrects_++] = {x0, y0, x1, y1};
  }
  void merge_() {
    bool again = true;
    while (again) {
      again = false;
      for (int i = 0; i < nrects_ && !again; i++)
        for (int j = i + 1; j < nrects_; j++) {
          Rect &a = out_[i], &b = out_[j];
          if (a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1) {
            a = {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
            out_[j] = out_[--nrects_];
            again = true;
            break;
          }
        }
    }
  }
  // Rectangles that cover a ring from inner_r to the edge of the screen, in bands of 24 rows.
  void ring_boxes_(float inner_r) {
    for (int y0 = 0; y0 < H; y0 += 24) {
      int y1 = y0 + 23;
      float near = y1 < 120 ? 120 - y1 - 1 : (y0 > 120 ? y0 - 120 : 0);
      float far = std::max(120 - y0, y1 - 119);
      int xo = (int) std::sqrt(120.0f * 120.0f - near * near) + 1;
      int xi = far < inner_r ? (int) std::sqrt(inner_r * inner_r - far * far) - 1 : 0;
      if (xi > 8) {
        add_(120 - xo, y0, 120 - xi, y1);
        add_(120 + xi, y0, 120 + xo, y1);
      } else {
        add_(120 - xo, y0, 120 + xo, y1);
      }
    }
  }

  // ---------- animated parts ----------

  void waves_() {
    const float k = 2.0f * 3.14159265f / 120.0f;
    for (int x = 0; x < W; x++) {
      front_[x] = simple_ >= 2 ? level_y_ : level_y_ - 4.0f * std::sin(k * (x + 40.0f * t_));
      back_[x] = simple_ >= 1 ? 1000.0f : level_y_ - 6.0f - 5.0f * std::sin(k * (x - 26.667f * t_));
    }
  }
  struct Bubble { float x, y, r, period, delay; };
  struct Drop { float x, y0, y1, period, delay; };
  static const Bubble &bubble_(int i) {
    static const Bubble B[6] = {{78, 214, 4, 3.2f, 0},      {104, 226, 2.5f, 2.4f, 0.7f}, {132, 222, 5, 3.8f, 1.1f},
                                {158, 216, 3, 2.8f, 0.3f}, {60, 200, 2, 2.6f, 1.6f},     {182, 200, 2.5f, 3.4f, 2.0f}};
    return B[i];
  }
  static const Drop &drop_(int i) {
    static const Drop D[4] = {{54, 30, 50, 1.1f, 0}, {34, 0, 26, 0.9f, 0.3f}, {206, 10, 34, 1.0f, 0.5f}, {188, 40, 58, 1.2f, 0.1f}};
    return D[i];
  }
  static float phase_(float t, float period, float delay) {
    float p = (t - delay) / period;
    return p - std::floor(p);
  }
  void bubble_box_(int i, float t) {
    const Bubble &b = bubble_(i);
    float y = b.y - 190.0f * phase_(t, b.period, b.delay);
    add_((int) (b.x - b.r) - 1, (int) (y - b.r) - 1, (int) (b.x + b.r) + 2, (int) (y + b.r) + 2);
  }
  void drop_box_(int i, float t) {
    const Drop &d = drop_(i);
    float dy = -60.0f + 300.0f * phase_(t, d.period, d.delay);
    add_((int) d.x - 3, (int) (d.y0 + dy) - 3, (int) d.x + 3, (int) (d.y1 + dy) + 3);
  }

  // ---------- shapes (anti-aliased, clipped to the rectangle being drawn) ----------

  void disc_(const Rect &c, float cx, float cy, float r, uint32_t color, float opa = 1.0f) {
    int x0 = std::max(c.x0, (int) (cx - r - 1)), x1 = std::min(c.x1, (int) (cx + r + 2));
    int y0 = std::max(c.y0, (int) (cy - r - 1)), y1 = std::min(c.y1, (int) (cy + r + 2));
    C col = rgb_(color);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float d2 = dx * dx + dy * dy;
        if (d2 > (r + 1) * (r + 1)) continue;
        blend_(x, y, col, std::min(1.0f, r + 0.5f - std::sqrt(d2)) * opa);
      }
  }
  void line_(const Rect &c, float ax, float ay, float bx, float by, float w, uint32_t color, float opa = 1.0f) {
    float h = w / 2.0f;
    int x0 = std::max(c.x0, (int) (std::min(ax, bx) - h - 1)), x1 = std::min(c.x1, (int) (std::max(ax, bx) + h + 2));
    int y0 = std::max(c.y0, (int) (std::min(ay, by) - h - 1)), y1 = std::min(c.y1, (int) (std::max(ay, by) + h + 2));
    float vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    C col = rgb_(color);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float px = x + 0.5f - ax, py = y + 0.5f - ay;
        float u = len2 > 0 ? std::max(0.0f, std::min(1.0f, (px * vx + py * vy) / len2)) : 0.0f;
        float dx = px - u * vx, dy = py - u * vy;
        float d2 = dx * dx + dy * dy;
        if (d2 > (h + 1) * (h + 1)) continue;
        blend_(x, y, col, std::min(1.0f, h + 0.5f - std::sqrt(d2)) * opa);
      }
  }
  // Arc of radius r (centre line) and width w from a0 to a1, degrees clockwise from the top.
  void arc_(const Rect &c, float r, float w, float a0, float a1, uint32_t color, float opa = 1.0f, bool round = true,
            float cx = 120.0f, float cy = 120.0f) {
    if (a1 < a0) return;
    float h = w / 2.0f, ro = r + h + 1, ri = std::max(0.0f, r - h - 1);
    int x0 = std::max(c.x0, (int) (cx - ro)), x1 = std::min(c.x1, (int) (cx + ro) + 1);
    int y0 = std::max(c.y0, (int) (cy - ro)), y1 = std::min(c.y1, (int) (cy + ro) + 1);
    bool whole = a1 - a0 >= 359.9f;
    const float rad = 3.14159265f / 180.0f;
    float span = (a1 - a0) / 2.0f, mid = (a0 + a1) / 2.0f;
    float ex0 = cx + r * std::sin(a0 * rad), ey0 = cy - r * std::cos(a0 * rad);
    float ex1 = cx + r * std::sin(a1 * rad), ey1 = cy - r * std::cos(a1 * rad);
    C col = rgb_(color);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float d2 = dx * dx + dy * dy;
        if (d2 > ro * ro || d2 < ri * ri) continue;
        float d = std::sqrt(d2);
        float sd = std::fabs(d - r) - h;
        if (!whole) {
          float ang = std::atan2(dx, -dy) / rad - mid;
          ang -= 360.0f * std::floor((ang + 180.0f) / 360.0f);
          float over = std::fabs(ang) - span;
          if (over > 0) {
            if (round) {
              float qx = x + 0.5f - (ang > 0 ? ex1 : ex0), qy = y + 0.5f - (ang > 0 ? ey1 : ey0);
              sd = std::sqrt(qx * qx + qy * qy) - h;
            } else {
              sd = std::max(sd, over * rad * d);
            }
          }
        }
        blend_(x, y, col, std::min(1.0f, 0.5f - sd) * opa);
      }
  }

  // ---------- the picture ----------

  void draw_(const Rect &c) {
    const Scene &s = scene_;
    if (s.boot) {
      boot_(c);
    } else {
      if (s.water) {
        water_(c);
      } else {
        fill_(c, 0x05070B);
      }
      if (s.sun) {
        const float rad = 3.14159265f / 180.0f;
        float turn = (float) (now_ / 100) * 0.9f;  // 360 degrees in 40 s, in steps of 100 ms
        for (int i = 0; i < 40; i++) {
          float a = (turn + i * 9.0f) * rad, sn = std::sin(a), cs = std::cos(a);
          line_(c, 120 + 101.5f * sn, 120 - 101.5f * cs, 120 + 114.5f * sn, 120 - 114.5f * cs, 3.0f, 0xFFD24A);
        }
        arc_(c, 97, 2.5f, 0, 360, 0xFFD24A);
      }
      if (s.rim) {
        arc_(c, 111, 9, -135, 135, 0x000000, 0.42f);
        uint32_t color = s.bump ? 0xFFFFFF : s.rim_color;
        if (s.rim_fill) arc_(c, 111, 9, s.rim_a0, std::max(s.rim_a1, s.rim_a0 + 0.1f), color);
        if (s.knob) {
          const float rad = 3.14159265f / 180.0f;
          float kx = 120 + 111 * std::sin(s.knob_a * rad), ky = 120 - 111 * std::cos(s.knob_a * rad);
          disc_(c, kx, ky, s.bump ? 10.5f : 8.5f, 0xFFFFFF);
          disc_(c, kx, ky, 4, s.rim_color);
        }
      }
      if (s.count) {
        arc_(c, 111, 10, 0, 360, 0x000000, 0.42f);
        if (s.count_frac > 0.002f) arc_(c, 111, 10, 0, 360.0f * s.count_frac, 0xFFFFFF);
      }
      if (s.plan) plan_(c);
      if (s.modes)
        for (int i = 0; i < MODE_COUNT; i++) {
          bool on = i == s.mode_index;
          arc_(c, 109, on ? 14 : 7, -160.0f + i * 64 + 6, -160.0f + (i + 1) * 64 - 6, on ? MODE_COLORS[i] : 0x2A3342);
        }
      if (s.alert) arc_(c, 111, 12, 0, 360, 0xFFB020, 0.675f + 0.325f * std::cos(2.0f * 3.14159265f * t_ / 1.8f));
    }
    mask_(c);
  }

  void fill_(const Rect &c, uint32_t color) {
    uint16_t v = pack_(rgb_(color));
    for (int y = c.y0; y <= c.y1; y++)
      for (int x = c.x0; x <= c.x1; x++) px_(x, y) = v;
  }

  // Black outside the round screen (only seen in the preview: the glass hides it).
  void mask_(const Rect &c) {
    for (int y = c.y0; y <= c.y1; y++)
      for (int x = c.x0; x <= c.x1; x++) {
        float dx = x + 0.5f - 120, dy = y + 0.5f - 120;
        float d2 = dx * dx + dy * dy;
        if (d2 < 119.0f * 119.0f) continue;
        blend_(x, y, {0, 0, 0}, std::sqrt(d2) - 119.5f);
      }
  }

  void water_(const Rect &c) {
    const Scene &s = scene_;
    const C back = rgb_(0xE8761E), front = rgb_(0x0B4A84), crest = rgb_(0xFFC48A);
    float cold_top = level_y_ + 8.0f;
    for (int y = c.y0; y <= c.y1; y++) {
      float yc = y + 0.5f;
      // Cold gradient: fades in over 60 px, then darkens down to 195 px below the level.
      float g = (yc - cold_top) / 300.0f;
      C cold = g < 0.2f ? lerp_(0x0E5F9E, 0x0C548F, g / 0.2f) : lerp_(0x0C548F, 0x04152E, (g - 0.2f) / 0.45f);
      int cold_a = g <= 0 ? 0 : (int) (std::min(1.0f, g / 0.2f) * 0.8f * 256.0f);
      for (int x = c.x0; x <= c.x1; x++) {
        C p = hot_[y];
        float cb = yc - back_[x] + 0.5f;
        if (cb > 0) p = mix_(p, back, (int) (std::min(1.0f, cb) * 0.55f * 256.0f));
        float cf = yc - front_[x] + 0.5f;
        if (cf > 0) p = mix_(p, front, (int) (std::min(1.0f, cf) * 256.0f));
        float cs = 1.75f - std::fabs(yc - front_[x]);
        if (cs > 0) p = mix_(p, crest, (int) (std::min(1.0f, cs) * 256.0f));
        if (cold_a) p = mix_(p, cold, cold_a);
        if (s.gray) {
          int l = (p.r * 54 + p.g * 183 + p.b * 19) * 154 >> 16;  // luminance x 0.6
          p = {(uint8_t) l, (uint8_t) l, (uint8_t) l};
        }
        if (s.heating) {
          float dx = x + 0.5f - 120.0f, dy = yc - 240.0f;
          float d = std::sqrt(dx * dx + dy * dy) / 180.0f;
          if (d < 1.0f) {
            C glow = d < 0.5f ? lerp_(0xFF7A1A, 0xE0480F, d / 0.5f) : rgb_(0xE0480F);
            float a = d < 0.5f ? 0.95f - 1.0f * d : 0.9f * (1.0f - d);
            p = mix_(p, glow, (int) (a * 256.0f));
          }
        }
        int dx = x - 120, dy = y - 120;
        int v = vignette_[dx * dx + dy * dy];
        if (v) p = mix_(p, {0, 0, 0}, v);
        px_(x, y) = dither_(p, x, y, s.gray);
      }
    }
    if (s.heating)
      for (int i = 0; i < 6; i++) {
        const Bubble &b = bubble_(i);
        float ph = phase_(t_, b.period, b.delay);
        disc_(c, b.x, b.y - 190.0f * ph, b.r, 0xFFD9B0, 0.9f * (1.0f - ph));
      }
    if (s.drops)
      for (int i = 0; i < 4; i++) {
        const Drop &d = drop_(i);
        float dy = -60.0f + 300.0f * phase_(t_, d.period, d.delay);
        line_(c, d.x, d.y0 + dy, d.x, d.y1 + dy, 2.5f, 0xFFFFFF, 0.4f);
      }
  }

  void plan_(const Rect &c) {
    const Scene &s = scene_;
    const float rad = 3.14159265f / 180.0f;
    arc_(c, 108, 16, 0, 360, 0x1A2230);
    for (int i = 0; i < s.nsegs; i++) arc_(c, 108, s.segs[i].width, s.segs[i].a0, s.segs[i].a1, s.segs[i].color, 1.0f, false);
    for (int h = 0; h < 4; h++) {
      float sn = std::sin(h * 90 * rad), cs = std::cos(h * 90 * rad);
      line_(c, 120 + 97 * sn, 120 - 97 * cs, 120 + 92 * sn, 120 - 92 * cs, 2, 0x93A1B8);
    }
    for (int i = 0; i < s.nmarks; i++) {
      float x = 120 + 108 * std::sin(s.marks[i] * rad), y = 120 - 108 * std::cos(s.marks[i] * rad);
      disc_(c, x, y, 7.25f, 0x05070B);
      disc_(c, x, y, 4.75f, 0xFFFFFF);
    }
    if (s.sel) arc_(c, 118, 3, s.sel_a0, s.sel_a1, 0xFFFFFF);
  }

  // Signed distance to the tank of the logo (rounded rectangle 66 x 108 at 84,34, radius 25).
  static float tank_sd_(float x, float y) {
    float qx = std::fabs(x - 117.0f) - 33.0f + 25.0f, qy = std::fabs(y - 88.0f) - 54.0f + 25.0f;
    float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - 25.0f;
  }

  void boot_(const Rect &c) {
    fill_(c, 0x061226);
    arc_(c, 112, 6, 0, 360, 0x12294D);
    float spin = 360.0f * phase_(t_, 1.6f, 0);
    arc_(c, 112, 6, spin, spin + 61.4f, 0x3D8BFF);
    // The tank: water with two waves inside, then the outline over it.
    const float k = 2.0f * 3.14159265f / 60.0f;
    const C white = rgb_(0xFFFFFF), light = rgb_(0x8FC0FF);
    int x0 = std::max(c.x0, 78), x1 = std::min(c.x1, 156), y0 = std::max(c.y0, 28), y1 = std::min(c.y1, 148);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float xc = x + 0.5f, yc = y + 0.5f;
        float sd = tank_sd_(xc, yc);
        if (sd > 4.5f) continue;
        if (sd < 0.5f) {
          float inside = std::min(1.0f, 0.5f - sd);
          float yb = 86.0f - 4.5f * std::sin(k * (xc - 48.0f * t_));
          float yf = 92.0f - 4.0f * std::sin(k * (xc + 70.6f * t_));
          blend_(x, y, light, std::min(1.0f, std::max(0.0f, yc - yb + 0.5f)) * 0.55f * inside);
          blend_(x, y, lerp_(0x4C97FF, 0x006FFF, (yc - 88.0f) / 72.0f), std::min(1.0f, std::max(0.0f, yc - yf + 0.5f)) * inside);
        }
        blend_(x, y, white, std::min(1.0f, 4.0f - std::fabs(sd)));
      }
    line_(c, 103, 142, 103, 153, 7, 0xFFFFFF);
    line_(c, 131, 142, 131, 153, 7, 0xFFFFFF);
    // The sun on the top right corner of the tank.
    disc_(c, 157, 48, 23, 0x061226);
    disc_(c, 157, 48, 9, 0xFFB84A);
    for (int i = 0; i < 8; i++) {
      float a = i * 45 * 3.14159265f / 180.0f, sn = std::sin(a), cs = std::cos(a);
      line_(c, 157 + 15 * sn, 48 - 15 * cs, 157 + 19 * sn, 48 - 19 * cs, 4, 0xFFB84A);
    }
  }

  uint16_t *buf_ = nullptr;
  int stride_ = W;
  bool swap_ = false, first_ = true;
  int simple_ = 0;
  Scene scene_, still_;
  uint32_t now_ = 0;
  float t_ = 0, level_y_ = 80;
  float front_[W], back_[W];
  C hot_[H];
  std::vector<uint8_t> vignette_;
  Rect *out_ = nullptr;
  int nrects_ = 0, max_ = 0;
};

}  // namespace twd
