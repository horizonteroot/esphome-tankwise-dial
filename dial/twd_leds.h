// TankWise Dial: what the 5 RGB LEDs say about the water heater. Plain C++, no ESPHome.
//
// Only for this board: the knob has no lights (docs/shared-code.md). It reads the same Dial
// the screens use and does not change it. The LEDs show the state of the water heater, not
// the screen, so they keep working while the screen is off; set_off_delay() can turn them
// off some time after the screen.
//
//   hot water running   blue, one blink per second
//   heating             orange-red, or yellow with solar surplus only. The blinks follow the
//                       power: one per second at full power, never slower than min_rate
//   not heating         steady, from blue (cold) through green to orange-red (cut-off)
//   nothing known       off
//
// A blink is a smooth rise and fall of the brightness, never a jump.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "twd_core.h"

namespace twd {

struct Rgb { float r = 0, g = 0, b = 0; };  // 0 to 1, as on a monitor (sRGB)

inline Rgb rgb(uint32_t hex) {
  return {((hex >> 16) & 0xFF) / 255.0f, ((hex >> 8) & 0xFF) / 255.0f, (hex & 0xFF) / 255.0f};
}

class Leds {
 public:
  enum class State : uint8_t { OFF, STEADY, GRID, SOLAR, WATER };
  static constexpr int COUNT = 5;
  static constexpr uint32_t GRID_COLOR = 0xFF4A12, SOLAR_COLOR = 0xFFC21A, WATER_COLOR = 0x1E78FF;
  static constexpr float STEADY_LEVEL = 0.85f;
  static constexpr float GAMMA = 2.2f;
  static constexpr uint32_t FLASH_MS = 70;
  static constexpr float FADE_OUT_S = 2.0f, FADE_IN_S = 0.5f;  // with the screen

  // ---------- settings ----------
  float brightness = 0.4f;        // 0 to 1, as the eye sees it. 0 = always off
  float cold = 38.0f;             // °C shown as full blue
  float min_rate = 0.2f;          // blinks per second with very little power
  uint32_t water_end_ms = 35000;  // the water has stopped this long after the last liter
  bool enabled = true;            // the switch
  // The LEDs turn off this long after the screen does, whatever the water heater is doing,
  // and come back when the screen turns on. Negative = never: they do not follow the screen.
  void set_off_delay(int64_t ms) {
    follow_screen_ = ms >= 0;
    off_delay_ms_ = follow_screen_ ? (uint32_t) std::min<int64_t>(ms, 0xFFFFFFFFu) : 0;
  }

  // ---------- inputs ----------
  // Total of the hot water meter, in liters. The first value only sets the reference, and so
  // does the first one after the meter was unknown: what ran meanwhile is not running now.
  void set_meter(float liters, uint32_t now) {
    if (ok(liters) && ok(meter_) && liters > meter_ + 0.05f && liters < meter_ + 500.0f) {
      water_ = true;
      water_last_ = now;
    }
    meter_ = liters;
  }
  void flash(Flash kind, uint32_t now) {
    flash_ = kind;
    flash_since_ = now;
  }

  // ---------- clock ----------
  void tick(const Dial &d, uint32_t now) {
    float dt = started_ ? std::min<uint32_t>(now - now_, 200) / 1000.0f : 0.0f;
    started_ = true;
    now_ = now;
    if (!d.connected()) {
      // Whatever ran while disconnected is not a liter that has just run
      water_ = false;
      meter_ = NA;
    }
    if (water_ && now - water_last_ >= water_end_ms) water_ = false;
    if (flash_ != Flash::NONE && now - flash_since_ >= FLASH_MS) flash_ = Flash::NONE;
    // At start-up the screen is on, so the count starts when it first turns off. Once the
    // time is up it stays up until the screen is back, however long that takes: the clock
    // goes back to 0 every 49 days.
    if (d.awake()) {
      screen_off_ = timed_out_ = false;
    } else if (!screen_off_) {
      screen_off_ = true;
      screen_off_since_ = now;
    }
    if (screen_off_ && now - screen_off_since_ >= off_delay_ms_) timed_out_ = true;
    bool lit = !(follow_screen_ && timed_out_);
    visible_ = lit ? std::min(1.0f, visible_ + dt / FADE_IN_S) : std::max(0.0f, visible_ - dt / FADE_OUT_S);

    State before = state_;
    state_ = state_of_(d);
    rate_ = state_ == State::WATER ? 1.0f : heating_() ? heating_rate_(d.r) : 0.0f;
    Rgb to;
    switch (state_) {
      case State::GRID: to = rgb(GRID_COLOR); break;
      case State::SOLAR: to = rgb(SOLAR_COLOR); break;
      case State::WATER: to = rgb(WATER_COLOR); break;
      case State::STEADY: to = temperature_color((d.r.tank_temp - cold) / (hot_(d.r) - cold)); break;
      case State::OFF: to = color_; break;  // fades out in the colour it had
    }
    if (before == State::OFF) color_ = to;
    // Blinks start from full brightness, so that there is no jump from the steady light
    if (rate_ > 0.0f && before != state_ && !(before == State::GRID && state_ == State::SOLAR) &&
        !(before == State::SOLAR && state_ == State::GRID))
      phase_ = 0.5f;
    phase_ = std::fmod(phase_ + rate_ * dt, 1.0f);
    float level = state_ == State::OFF ? 0.0f : rate_ > 0.0f ? 0.5f - 0.5f * std::cos(phase_ * 6.2831853f) : STEADY_LEVEL;
    // Colour and brightness of a new state arrive in about half a second
    float k = 1.0f - std::exp(-dt / 0.15f);
    color_.r += (to.r - color_.r) * k;
    color_.g += (to.g - color_.g) * k;
    color_.b += (to.b - color_.b) * k;
    if (before != state_) offset_ = shown_ - level;
    offset_ *= 1.0f - k;
    shown_ = std::max(0.0f, std::min(1.0f, level + offset_));
  }

  // ---------- outputs ----------
  State state() const { return state_; }
  float rate() const { return rate_; }    // blinks per second, 0 = steady
  float level() const { return shown_; }  // 0 to 1, before the configured brightness
  Rgb color() const { return color_; }
  float visible() const { return visible_; }  // 1 = lit, 0 = turned off with the screen

  // What LED i has to be sent, 0 to 255 per channel, already corrected for the eye: the light
  // must have no gamma of its own. At a low brightness there are few steps between off and
  // full, so the 5 LEDs share out the rounding and the blink stays smooth.
  void pixel(int i, uint8_t &r, uint8_t &g, uint8_t &b) const {
    r = g = b = 0;
    if (!enabled || brightness <= 0.0f) return;
    Rgb c = color_;
    float l = shown_ * brightness * visible_;
    // A flash answers a gesture, and gestures only count with the screen on
    if (flash_ != Flash::NONE && !(follow_screen_ && timed_out_)) {
      c = flash_ == Flash::ERROR ? rgb(0xFF1A1A) : flash_ == Flash::LIMIT ? rgb(0xFFB021) : rgb(0xFFFFFF);
      l = std::min(1.0f, brightness * 2.0f + 0.2f);
    }
    float share = ((i * 2) % COUNT + 0.5f) / COUNT;
    r = channel_(c.r * l, share);
    g = channel_(c.g * l, share);
    b = channel_(c.b * l, share);
  }

  // 0 = blue, 1 = orange-red, through green and yellow.
  static Rgb temperature_color(float p) {
    static const float STOPS[5][4] = {// position, hue, saturation, lightness
                                      {0.0f, 215, 1.0f, 0.55f},
                                      {0.3f, 180, 0.85f, 0.45f},
                                      {0.55f, 135, 0.75f, 0.48f},
                                      {0.78f, 55, 0.95f, 0.50f},
                                      {1.0f, 14, 1.0f, 0.54f}};
    p = std::max(0.0f, std::min(1.0f, p));
    int i = 1;
    while (i < 4 && p > STOPS[i][0]) i++;
    const float *a = STOPS[i - 1], *b = STOPS[i];
    float k = (p - a[0]) / (b[0] - a[0]);
    return hsl_(a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k, a[3] + (b[3] - a[3]) * k);
  }

 protected:
  bool heating_() const { return state_ == State::GRID || state_ == State::SOLAR; }
  State state_of_(const Dial &d) const {
    const Remote &r = d.r;
    if (!d.online()) return State::OFF;
    if (water_) return State::WATER;
    bool powered = ok(r.actuator_power) && r.actuator_power > 50.0f;
    // A regulator in automatic takes surplus only, unless TankWise says it is heating for
    // another reason. If in doubt it is not "solar only".
    bool paid = r.heating == 1 && r.origin != Origin::SOLAR && r.origin != Origin::NONE;
    if (r.heating == 1 && r.origin == Origin::SOLAR) return State::SOLAR;
    if (!paid && r.actuator == Actuator::AUTOMATIC && powered) return State::SOLAR;
    if (r.heating == 1 || powered) return State::GRID;
    return ok(r.tank_temp) ? State::STEADY : State::OFF;
  }
  // The power as a share of what the element takes. Without a reading (a plain relay), or
  // before TankWise has learned the power, it is full power. A reading of hardly any power is
  // the slowest blink, not the fastest.
  float heating_rate_(const Remote &r) const {
    if (!ok(r.actuator_power) || !ok(r.heater_power) || r.heater_power <= 0.0f) return 1.0f;
    return std::max(min_rate, std::min(1.0f, r.actuator_power / r.heater_power));
  }
  float hot_(const Remote &r) const {
    float hot = ok(r.cutoff) ? r.cutoff : 65.0f;
    return std::max(hot, cold + 1.0f);
  }
  static uint8_t channel_(float v, float share) {
    float linear = std::pow(std::max(0.0f, std::min(1.0f, v)), GAMMA) * 255.0f;
    return (uint8_t) std::min(255.0f, std::floor(linear + share));
  }
  static Rgb hsl_(float h, float s, float l) {
    auto f = [&](float n) {
      float k = std::fmod(n + h / 30.0f, 12.0f), a = s * std::min(l, 1.0f - l);
      return l - a * std::max(-1.0f, std::min(std::min(k - 3.0f, 9.0f - k), 1.0f));
    };
    return {f(0), f(8), f(4)};
  }

  State state_ = State::OFF;
  Rgb color_;
  float phase_ = 0, rate_ = 0, shown_ = 0, offset_ = 0, visible_ = 1;
  float meter_ = NA;
  bool water_ = false, started_ = false;
  bool follow_screen_ = false, screen_off_ = false, timed_out_ = false;
  uint32_t now_ = 0, water_last_ = 0, flash_since_ = 0, off_delay_ms_ = 0, screen_off_since_ = 0;
  Flash flash_ = Flash::NONE;
};

inline Leds &leds() {
  static Leds instance;
  return instance;
}

}  // namespace twd
