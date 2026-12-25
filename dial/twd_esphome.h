// TankWise Dial and TankWise Knob: joins the core and the renderer to LVGL.
//
// The picture is one RGB565 buffer drawn by twd::Renderer and shown by a plain LVGL object;
// the texts are LVGL labels declared in packages/ui.yaml. Only this file needs LVGL.
#pragma once

#include <lvgl.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "twd_core.h"
#include "twd_render.h"

namespace twd {

class Ui {
 public:
  // Widgets of packages/ui.yaml.
  lv_obj_t *gfx{}, *texts{}, *top{}, *hero{}, *unit{}, *sub{}, *foot{};
  lv_obj_t *boot{}, *status{}, *probes{}, *probe_outlet{}, *probe_bottom{}, *probe_inlet{};
  // Hero fonts, named after their size in the 240 px design.
  const lv_font_t *font92{}, *font70{}, *font66{}, *font56{}, *font43{};
  uint32_t frames = 0;  // frames drawn, for the fps sensor

  void begin() {
    buf_ = lv_draw_buf_create(Renderer::W, Renderer::H, LV_COLOR_FORMAT_RGB565, 0);
    if (buf_ == nullptr) return;
    ren_.begin((uint16_t *) buf_->data, (int) (buf_->header.stride / 2));
    lv_obj_add_event_cb(gfx, draw_cb_, LV_EVENT_DRAW_MAIN, this);
  }
  bool ready() const { return buf_ != nullptr; }

  // Tells the core whether anything can be shown at all, every frame. It cannot when LVGL
  // did not start, when the display driver did not start, or when there was no memory for
  // the picture. The core then ignores every gesture and sends nothing (see
  // Dial::set_display_failed). One line in the log, the first time. Returns true if failed.
  bool check(Dial &d, bool lvgl_failed, bool panel_failed) {
    bool failed = lvgl_failed || panel_failed || !ready();
    if (failed && !d.display_failed()) {
      ESP_LOGE("tankwise", "Display problem (%s): the ring, taps and presses are ignored and no order is sent",
               lvgl_failed ? "LVGL did not start" : panel_failed ? "the display did not start" : "no memory for the picture");
    }
    d.set_display_failed(failed);
    return failed;
  }
  void set_simple(int level) { ren_.set_simple(level); }
  // Redraw everything on the next update (after the screen was off).
  void invalidate() { force_ = true; }

  void update(const Frame &f, uint32_t now) {
    if (buf_ == nullptr) return;
    if (force_) {
      ren_.begin((uint16_t *) buf_->data, (int) (buf_->header.stride / 2));
      force_ = false;
    }
    Rect rects[24];
    int n = ren_.update(f.scene, now, rects, 24);
    lv_area_t base;
    lv_obj_get_coords(gfx, &base);
    for (int i = 0; i < n; i++) {
      lv_area_t a;
      a.x1 = base.x1 + rects[i].x0;
      a.y1 = base.y1 + rects[i].y0;
      a.x2 = base.x1 + rects[i].x1;
      a.y2 = base.y1 + rects[i].y1;
      lv_obj_invalidate_area(gfx, &a);
    }
    if (f.view != view_ || first_) {
      show_(boot, f.view == View::BOOT);
      show_(probes, f.view == View::PROBES);
      show_(texts, f.view != View::BOOT && f.view != View::PROBES);
    }
    text_(top, top_, f.top);
    text_(hero, hero_, f.hero);
    text_(unit, unit_, f.unit);
    text_(sub, sub_, f.sub);
    text_(foot, foot_, f.foot);
    text_(status, status_, f.status);
    text_(probe_outlet, probe_outlet_, f.probe_outlet);
    text_(probe_bottom, probe_bottom_, f.probe_bottom);
    text_(probe_inlet, probe_inlet_, f.probe_inlet);
    if (f.unit.empty() != unit_hidden_ || first_) {
      unit_hidden_ = f.unit.empty();
      show_(unit, !unit_hidden_);
    }
    if (f.hero_size != hero_size_ || first_) {
      hero_size_ = f.hero_size;
      const lv_font_t *font = f.hero_size >= 92   ? font92
                              : f.hero_size >= 70 ? font70
                              : f.hero_size >= 66 ? font66
                              : f.hero_size >= 56 ? font56
                                                  : font43;
      lv_obj_set_style_text_font(hero, font, 0);
      lv_obj_set_style_text_letter_space(hero, (int) std::lround((f.hero_size >= 92 ? -2 : -1) * Renderer::S), 0);
    }
    if (f.ink != ink_ || first_) {
      ink_ = f.ink;
      lv_color_t c = lv_color_hex(f.ink);
      lv_obj_set_style_text_color(hero, c, 0);
      lv_obj_set_style_text_color(unit, c, 0);
      lv_obj_set_style_text_color(sub, c, 0);
      lv_obj_set_style_text_color(foot, c, 0);
    }
    if (f.top_color != top_color_ || first_) {
      top_color_ = f.top_color;
      lv_obj_set_style_text_color(top, lv_color_hex(f.top_color), 0);
    }
    view_ = f.view;
    first_ = false;
  }

 protected:
  static void draw_cb_(lv_event_t *e) {
    Ui *ui = (Ui *) lv_event_get_user_data(e);
    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = ui->buf_;
    lv_area_t coords;
    lv_obj_get_coords(ui->gfx, &coords);
    lv_draw_image(lv_event_get_layer(e), &dsc, &coords);
  }
  static void show_(lv_obj_t *obj, bool visible) { lv_obj_set_hidden(obj, !visible); }
  void text_(lv_obj_t *label, std::string &shown, const std::string &text) {
    if (!first_ && shown == text) return;
    shown = text;
    lv_label_set_text(label, text.c_str());
  }

  lv_draw_buf_t *buf_{};
  Renderer ren_;
  bool first_ = true, force_ = false, unit_hidden_ = false;
  View view_ = View::BOOT;
  int hero_size_ = 0;
  uint32_t ink_ = 0, top_color_ = 0;
  std::string top_, hero_, unit_, sub_, foot_, status_, probe_outlet_, probe_bottom_, probe_inlet_;
};

// The clock of the device. The preview moves it forward to jump from one screen to another.
inline uint32_t &clock_offset() {
  static uint32_t offset = 0;
  return offset;
}
inline uint32_t now() { return esphome::millis() + clock_offset(); }

inline Ui &ui() {
  static Ui instance;
  return instance;
}

}  // namespace twd
