// TankWise Dial and TankWise Knob: draws everything that is not text into an RGB565 buffer.
//
// The water (hot above, cold below, a moving wave between them), the rings and the boot logo.
// Plain C++ with no ESPHome or LVGL dependency: the same pixels on the device, in the SDL
// preview and in the tests. update() redraws only what changed and reports those rectangles,
// so a still screen with moving water only costs the strip around the wave.
//
// The design is drawn on a 240 px circle. A board with another screen puts a twd_board.h next
// to this file that defines TWD_SIZE (the side of the square, in pixels): every position,
// width and speed is scaled by TWD_SIZE / 240. Nothing is ever drawn small and stretched.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#if __has_include("twd_board.h")
#include "twd_board.h"
#endif
#ifndef TWD_SIZE
#define TWD_SIZE 240
#endif

#include "twd_core.h"

namespace twd {

struct Rect { int x0, y0, x1, y1; };  // inclusive

class Renderer {
 public:
  static constexpr int W = TWD_SIZE, H = TWD_SIZE;
  // Pixels per design unit, and the centre (and radius) of the round screen.
  static constexpr float S = TWD_SIZE / 240.0f, C0 = TWD_SIZE / 2.0f;

  // buffer: W x H pixels, stride in pixels. swap_bytes: store each pixel big-endian.
  void begin(uint16_t *buffer, int stride, bool swap_bytes = false) {
    buf_ = buffer;
    stride_ = stride;
    swap_ = swap_bytes;
    // Darkening towards the edge, by squared distance to the centre in steps of 4
    vignette_.resize((size_t) (C0 * C0) / 4 + 2);
    for (size_t i = 0; i < vignette_.size(); i++) {
      float d = std::sqrt((float) (i * 4 + 2)) / C0;
      float a = d <= 0.62f ? 0.0f : std::min(1.0f, (d - 0.62f) / 0.38f) * 0.62f;
      vignette_[i] = (uint8_t) std::lround(a * 255.0f);
    }
    for (int y = 0; y < H; y++) {
      float t = (float) y / H;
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
    // The picture without what moves on its own, and without the rim the ring moves
    Scene still, base;
    memcpy((void *) &still, (const void *) &scene, sizeof(Scene));
    still.level = 0;
    still.count_frac = 0;
    memcpy((void *) &base, (const void *) &still, sizeof(Scene));
    base.rim_a0 = base.rim_a1 = base.knob_a = 0;
    base.bump = false;
    bool full = first_ || memcmp((const void *) &base, (const void *) &base_, sizeof(Scene)) != 0;
    bool rim = !full && memcmp((const void *) &still, (const void *) &still_, sizeof(Scene)) != 0;
    float target_y = scene.level * H;
    if (first_ || !scene.water) level_y_ = target_y;
    float old_y = level_y_;
    if (!first_) {
      float dt = (float) (now_ms - now_) / 1000.0f;
      float diff = target_y - level_y_;
      level_y_ = std::fabs(diff) < 0.3f * S ? target_y : level_y_ + diff * (1.0f - std::exp(-dt / 0.16f));
    }
    uint32_t prev = now_;
    float prev_count = scene_.count_frac;
    memcpy((void *) &scene_, (const void *) &scene, sizeof(Scene));
    memcpy((void *) &still_, (const void *) &still, sizeof(Scene));
    memcpy((void *) &base_, (const void *) &base, sizeof(Scene));
    now_ = now_ms;
    t_ = (float) (now_ms % 3600000u) / 1000.0f;
    if (scene.water) waves_();
    if (full) {
      add_(0, 0, W - 1, H - 1);
    } else {
      float t_prev = (float) (prev % 3600000u) / 1000.0f;
      if (scene.water) {
        float lo = std::min(old_y, level_y_), hi = std::max(old_y, level_y_);
        // A moving level also moves the cold gradient below it, as far as it goes.
        add_(0, (int) (lo - 13.0f * S), W - 1, (int) (hi + (hi - lo > 0.01f ? 204.0f : 8.0f) * S) + 1);
      }
      // Only the track of the rim: the ring of the device moved its knob or its fill
      if (rim) ring_boxes_(99.0f * S);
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
      // The countdown only changes where its arc ends
      if (scene.count && prev_count != scene.count_frac)
        arc_box_(111.0f * S, 10.0f * S, 360.0f * scene.count_frac, 360.0f * prev_count);
      if (scene.alert) ring_boxes_(104.0f * S);
      if (scene.boot) {
        // The spinner only changes at its two ends
        float a0 = 360.0f * phase_(t_prev, 1.6f, 0), a1 = 360.0f * phase_(t_, 1.6f, 0);
        if (a1 < a0) a1 += 360.0f;
        if (a1 - a0 > 120.0f) {
          ring_boxes_(108.0f * S);
        } else {
          arc_box_(112.0f * S, 6.0f * S, a0, a1);
          arc_box_(112.0f * S, 6.0f * S, a0 + 61.4f, a1 + 61.4f);
        }
        add_((int) (80.0f * S), (int) (74.0f * S), (int) (154.0f * S) + 1, (int) (104.0f * S) + 1);
      }
      if (scene.sun && now_ms / 100 != prev / 100) ring_boxes_(99.0f * S);
    }
    merge_();
    for (int i = 0; i < nrects_; i++) draw_(out_[i]);
    first_ = false;
    return nrects_;
  }

  float level_y() const { return level_y_; }

 protected:
  struct C { uint8_t r, g, b; };

  static constexpr float RAD = 3.14159265f / 180.0f;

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
  // Rectangles that cover a ring from inner_r to the edge of the screen, in ten bands of rows.
  void ring_boxes_(float inner_r) {
    const int band = H / 10;
    const float c = C0;
    for (int y0 = 0; y0 < H; y0 += band) {
      int y1 = std::min(H - 1, y0 + band - 1);
      float near = y1 < c ? c - y1 - 1 : (y0 > c ? y0 - c : 0);
      float far = std::max(c - y0, y1 - c + 1);
      int xo = (int) std::sqrt(std::max(0.0f, c * c - near * near)) + 1;
      int xi = far < inner_r ? (int) std::sqrt(inner_r * inner_r - far * far) - 1 : 0;
      if (xi > 8) {
        add_((int) c - xo, y0, (int) c - xi, y1);
        add_((int) c + xi, y0, (int) c + xo, y1);
      } else {
        add_((int) c - xo, y0, (int) c + xo, y1);
      }
    }
  }
  // The box around a piece of arc (centre line r, width w), from a0 to a1 in degrees.
  static Rect arc_bounds_(float cx, float cy, float r, float w, float a0, float a1) {
    float pad = w / 2.0f + 2.0f;
    if (a1 - a0 >= 300.0f)
      return {(int) (cx - r - pad), (int) (cy - r - pad), (int) (cx + r + pad) + 1, (int) (cy + r + pad) + 1};
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    int n = std::max(1, (int) std::ceil((a1 - a0) / 5.0f));
    for (int i = 0; i <= n; i++) {
      float a = (a0 + (a1 - a0) * i / n) * RAD;
      float x = cx + r * std::sin(a), y = cy - r * std::cos(a);
      x0 = std::min(x0, x);
      y0 = std::min(y0, y);
      x1 = std::max(x1, x);
      y1 = std::max(y1, y);
    }
    return {(int) (x0 - pad), (int) (y0 - pad), (int) (x1 + pad) + 1, (int) (y1 + pad) + 1};
  }
  void arc_box_(float r, float w, float a0, float a1) {
    if (a1 < a0) std::swap(a0, a1);
    Rect b = arc_bounds_(C0, C0, r, w, a0, a1);
    add_(b.x0, b.y0, b.x1, b.y1);
  }

  // ---------- animated parts ----------

  void waves_() {
    const float k = 2.0f * 3.14159265f / (120.0f * S);
    front_min_ = back_min_ = 1e9f;
    front_max_ = -1e9f;
    for (int x = 0; x < W; x++) {
      front_[x] = simple_ >= 2 ? level_y_ : level_y_ - 4.0f * S * std::sin(k * (x + 40.0f * S * t_));
      back_[x] = simple_ >= 1 ? 1e6f : level_y_ - 6.0f * S - 5.0f * S * std::sin(k * (x - 26.667f * S * t_));
      front_min_ = std::min(front_min_, front_[x]);
      front_max_ = std::max(front_max_, front_[x]);
      back_min_ = std::min(back_min_, back_[x]);
    }
  }
  struct Bubble { float x, y, r, period, delay; };
  struct Drop { float x, y0, y1, period, delay; };
  // In design units (240 px): scaled where they are used.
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
    float x = b.x * S, y = (b.y - 190.0f * phase_(t, b.period, b.delay)) * S, r = b.r * S;
    add_((int) (x - r) - 1, (int) (y - r) - 1, (int) (x + r) + 2, (int) (y + r) + 2);
  }
  void drop_box_(int i, float t) {
    const Drop &d = drop_(i);
    float dy = -60.0f + 300.0f * phase_(t, d.period, d.delay);
    int pad = (int) (2.0f * S) + 2;
    add_((int) (d.x * S) - pad, (int) ((d.y0 + dy) * S) - pad, (int) (d.x * S) + pad, (int) ((d.y1 + dy) * S) + pad);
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
  // Only the box around the arc is visited, and no angle is computed for any pixel: which
  // side of each end a pixel is on comes from two cross products.
  void arc_(const Rect &c, float r, float w, float a0, float a1, uint32_t color, float opa = 1.0f, bool round = true,
            float cx = C0, float cy = C0) {
    if (a1 < a0) return;
    float h = w / 2.0f, ro = r + h + 1, ri = std::max(0.0f, r - h - 1);
    Rect b = arc_bounds_(cx, cy, r, w, a0, a1);
    int x0 = std::max(c.x0, b.x0), x1 = std::min(c.x1, b.x1);
    int y0 = std::max(c.y0, b.y0), y1 = std::min(c.y1, b.y1);
    if (x0 > x1 || y0 > y1) return;
    bool whole = a1 - a0 >= 359.9f, wide = a1 - a0 > 180.0f;
    // Unit vectors of the two ends, and the points where the centre line ends
    float s0 = std::sin(a0 * RAD), c0 = -std::cos(a0 * RAD), s1 = std::sin(a1 * RAD), c1 = -std::cos(a1 * RAD);
    float ex0 = cx + r * s0, ey0 = cy + r * c0, ex1 = cx + r * s1, ey1 = cy + r * c1;
    C col = rgb_(color);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float d2 = dx * dx + dy * dy;
        if (d2 > ro * ro || d2 < ri * ri) continue;
        float sd = std::fabs(std::sqrt(d2) - r) - h;
        if (!whole) {
          // Pixels before the start or after the end, by how far (positive = outside)
          float before = -(s0 * dy - c0 * dx), after = s1 * dy - c1 * dx;
          float over = wide ? std::min(before, after) : std::max(before, after);
          if (!round) {
            sd = std::max(sd, over);
          } else if (over > 0) {
            float q0x = x + 0.5f - ex0, q0y = y + 0.5f - ey0, q1x = x + 0.5f - ex1, q1y = y + 0.5f - ey1;
            sd = std::sqrt(std::min(q0x * q0x + q0y * q0y, q1x * q1x + q1y * q1y)) - h;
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
        float turn = (float) (now_ / 100) * 0.9f;  // 360 degrees in 40 s, in steps of 100 ms
        for (int i = 0; i < 40; i++) {
          float a = (turn + i * 9.0f) * RAD, sn = std::sin(a), cs = std::cos(a);
          line_(c, C0 + 101.5f * S * sn, C0 - 101.5f * S * cs, C0 + 114.5f * S * sn, C0 - 114.5f * S * cs, 3.0f * S,
                0xFFD24A);
        }
        arc_(c, 97 * S, 2.5f * S, 0, 360, 0xFFD24A);
      }
      if (s.rim) {
        arc_(c, 111 * S, 9 * S, -135, 135, 0x000000, 0.42f);
        uint32_t color = s.bump ? 0xFFFFFF : s.rim_color;
        if (s.rim_fill) arc_(c, 111 * S, 9 * S, s.rim_a0, std::max(s.rim_a1, s.rim_a0 + 0.1f), color);
        if (s.knob) {
          float kx = C0 + 111 * S * std::sin(s.knob_a * RAD), ky = C0 - 111 * S * std::cos(s.knob_a * RAD);
          disc_(c, kx, ky, (s.bump ? 10.5f : 8.5f) * S, 0xFFFFFF);
          disc_(c, kx, ky, 4 * S, s.rim_color);
        }
      }
      if (s.count) {
        arc_(c, 111 * S, 10 * S, 0, 360, 0x000000, 0.42f);
        if (s.count_frac > 0.002f) arc_(c, 111 * S, 10 * S, 0, 360.0f * s.count_frac, 0xFFFFFF);
      }
      if (s.plan) plan_(c);
      if (s.modes)
        for (int i = 0; i < MODE_COUNT; i++) {
          bool on = i == s.mode_index;
          arc_(c, 109 * S, (on ? 14 : 7) * S, -160.0f + i * 64 + 6, -160.0f + (i + 1) * 64 - 6,
               on ? MODE_COLORS[i] : 0x2A3342);
        }
      if (s.alert)
        arc_(c, 111 * S, 12 * S, 0, 360, 0xFFB020, 0.675f + 0.325f * std::cos(2.0f * 3.14159265f * t_ / 1.8f));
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
    const float inner = (C0 - 1.0f) * (C0 - 1.0f);
    for (int y = c.y0; y <= c.y1; y++)
      for (int x = c.x0; x <= c.x1; x++) {
        float dx = x + 0.5f - C0, dy = y + 0.5f - C0;
        float d2 = dx * dx + dy * dy;
        if (d2 < inner) continue;
        blend_(x, y, {0, 0, 0}, std::sqrt(d2) - (C0 - 0.5f));
      }
  }

  int vignette_at_(int x, int y) const {
    int dx = x - W / 2, dy = y - H / 2;
    size_t i = (size_t) (dx * dx + dy * dy) >> 2;
    return vignette_[i < vignette_.size() ? i : vignette_.size() - 1];
  }

  void water_(const Rect &c) {
    const Scene &s = scene_;
    const C back = rgb_(0xE8761E), front = rgb_(0x0B4A84), crest = rgb_(0xFFC48A);
    const float crest_h = 1.75f * S;
    float cold_top = level_y_ + 8.0f * S;
    for (int y = c.y0; y <= c.y1; y++) {
      float yc = y + 0.5f;
      // Cold gradient: fades in over 60 units, then darkens down to 195 units below the level.
      float g = (yc - cold_top) / (300.0f * S);
      C cold = g < 0.2f ? lerp_(0x0E5F9E, 0x0C548F, g / 0.2f) : lerp_(0x0C548F, 0x04152E, (g - 0.2f) / 0.45f);
      int cold_a = g <= 0 ? 0 : (int) (std::min(1.0f, g / 0.2f) * 0.8f * 256.0f);
      // Rows the waves do not cross have one colour before the glow and the vignette
      bool above = yc + 0.5f <= std::min(back_min_, front_min_ - crest_h);
      bool below = yc - 1.0f >= front_max_ + crest_h;
      C flat = hot_[y];
      if (below) {
        flat = front;
        if (cold_a) flat = mix_(flat, cold, cold_a);
      }
      for (int x = c.x0; x <= c.x1; x++) {
        C p = flat;
        if (!above && !below) {
          float cb = yc - back_[x] + 0.5f;
          if (cb > 0) p = mix_(p, back, (int) (std::min(1.0f, cb) * 0.55f * 256.0f));
          float cf = yc - front_[x] + 0.5f;
          if (cf > 0) p = mix_(p, front, (int) (std::min(1.0f, cf) * 256.0f));
          float cs = crest_h - std::fabs(yc - front_[x]);
          if (cs > 0) p = mix_(p, crest, (int) (std::min(1.0f, cs) * 256.0f));
          if (cold_a) p = mix_(p, cold, cold_a);
        }
        if (s.gray) {
          int l = (p.r * 54 + p.g * 183 + p.b * 19) * 154 >> 16;  // luminance x 0.6
          p = {(uint8_t) l, (uint8_t) l, (uint8_t) l};
        }
        if (s.heating) {
          float dx = x + 0.5f - C0, dy = yc - H;
          float d2 = dx * dx + dy * dy;
          if (d2 < 180.0f * S * 180.0f * S) {
            float d = std::sqrt(d2) / (180.0f * S);
            C glow = d < 0.5f ? lerp_(0xFF7A1A, 0xE0480F, d / 0.5f) : rgb_(0xE0480F);
            float a = d < 0.5f ? 0.95f - 1.0f * d : 0.9f * (1.0f - d);
            p = mix_(p, glow, (int) (a * 256.0f));
          }
        }
        int v = vignette_at_(x, y);
        if (v) p = mix_(p, {0, 0, 0}, v);
        px_(x, y) = dither_(p, x, y, s.gray);
      }
    }
    if (s.heating)
      for (int i = 0; i < 6; i++) {
        const Bubble &b = bubble_(i);
        float ph = phase_(t_, b.period, b.delay);
        disc_(c, b.x * S, (b.y - 190.0f * ph) * S, b.r * S, 0xFFD9B0, 0.9f * (1.0f - ph));
      }
    if (s.drops)
      for (int i = 0; i < 4; i++) {
        const Drop &d = drop_(i);
        float dy = -60.0f + 300.0f * phase_(t_, d.period, d.delay);
        line_(c, d.x * S, (d.y0 + dy) * S, d.x * S, (d.y1 + dy) * S, 2.5f * S, 0xFFFFFF, 0.4f);
      }
  }

  void plan_(const Rect &c) {
    const Scene &s = scene_;
    arc_(c, 108 * S, 16 * S, 0, 360, 0x1A2230);
    for (int i = 0; i < s.nsegs; i++)
      arc_(c, 108 * S, s.segs[i].width * S, s.segs[i].a0, s.segs[i].a1, s.segs[i].color, 1.0f, false);
    for (int h = 0; h < 4; h++) {
      float sn = std::sin(h * 90 * RAD), cs = std::cos(h * 90 * RAD);
      line_(c, C0 + 97 * S * sn, C0 - 97 * S * cs, C0 + 92 * S * sn, C0 - 92 * S * cs, 2 * S, 0x93A1B8);
    }
    for (int i = 0; i < s.nmarks; i++) {
      float x = C0 + 108 * S * std::sin(s.marks[i] * RAD), y = C0 - 108 * S * std::cos(s.marks[i] * RAD);
      disc_(c, x, y, 7.25f * S, 0x05070B);
      disc_(c, x, y, 4.75f * S, 0xFFFFFF);
    }
    if (s.sel) arc_(c, 118 * S, 3 * S, s.sel_a0, s.sel_a1, 0xFFFFFF);
  }

  // Signed distance, in pixels, to the tank of the logo (rounded rectangle 66 x 108 at 84,34,
  // radius 25, in design units).
  static float tank_sd_(float x, float y) {
    float qx = std::fabs(x - 117.0f * S) - 8.0f * S, qy = std::fabs(y - 88.0f * S) - 29.0f * S;
    float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - 25.0f * S;
  }

  void boot_(const Rect &c) {
    fill_(c, 0x061226);
    arc_(c, 112 * S, 6 * S, 0, 360, 0x12294D);
    float spin = 360.0f * phase_(t_, 1.6f, 0);
    arc_(c, 112 * S, 6 * S, spin, spin + 61.4f, 0x3D8BFF);
    // The tank: water with two waves inside, then the outline over it.
    const float k = 2.0f * 3.14159265f / (60.0f * S), line = 3.5f * S;
    const C white = rgb_(0xFFFFFF), light = rgb_(0x8FC0FF);
    int x0 = std::max(c.x0, (int) (78 * S)), x1 = std::min(c.x1, (int) (156 * S) + 1);
    int y0 = std::max(c.y0, (int) (28 * S)), y1 = std::min(c.y1, (int) (148 * S) + 1);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        float xc = x + 0.5f, yc = y + 0.5f;
        float sd = tank_sd_(xc, yc);
        if (sd > line + 1.0f) continue;
        if (sd < 0.5f) {
          float inside = std::min(1.0f, 0.5f - sd);
          float yb = 86.0f * S - 4.5f * S * std::sin(k * (xc - 48.0f * S * t_));
          float yf = 92.0f * S - 4.0f * S * std::sin(k * (xc + 70.6f * S * t_));
          blend_(x, y, light, std::min(1.0f, std::max(0.0f, yc - yb + 0.5f)) * 0.55f * inside);
          blend_(x, y, lerp_(0x4C97FF, 0x006FFF, (yc - 88.0f * S) / (72.0f * S)),
                 std::min(1.0f, std::max(0.0f, yc - yf + 0.5f)) * inside);
        }
        blend_(x, y, white, std::min(1.0f, line + 0.5f - std::fabs(sd)));
      }
    line_(c, 103 * S, 142 * S, 103 * S, 153 * S, 7 * S, 0xFFFFFF);
    line_(c, 131 * S, 142 * S, 131 * S, 153 * S, 7 * S, 0xFFFFFF);
    // The sun on the top right corner of the tank.
    disc_(c, 157 * S, 48 * S, 23 * S, 0x061226);
    disc_(c, 157 * S, 48 * S, 9 * S, 0xFFB84A);
    for (int i = 0; i < 8; i++) {
      float a = i * 45 * RAD, sn = std::sin(a), cs = std::cos(a);
      line_(c, (157 + 15 * sn) * S, (48 - 15 * cs) * S, (157 + 19 * sn) * S, (48 - 19 * cs) * S, 4 * S, 0xFFB84A);
    }
  }

  uint16_t *buf_ = nullptr;
  int stride_ = W;
  bool swap_ = false, first_ = true;
  int simple_ = 0;
  Scene scene_{}, still_{}, base_{};
  uint32_t now_ = 0;
  float t_ = 0, level_y_ = H / 3.0f;
  float front_[W], back_[W];
  float front_min_ = 0, front_max_ = 0, back_min_ = 0;
  C hot_[H];
  std::vector<uint8_t> vignette_;
  Rect *out_ = nullptr;
  int nrects_ = 0, max_ = 0;
};

}  // namespace twd
