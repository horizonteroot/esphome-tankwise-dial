// TankWise Dial: simulated data for the SDL preview and the tests. Not part of the firmware.
//
// show() drives a Dial into each of the 14 screens through the same inputs the device gets
// (values, ring, button, clock), so what the preview shows is what the real logic produces.
#pragma once

#if __has_include("twd_core.h")
#include "twd_core.h"
#else
#include "../dial/twd_core.h"
#endif

namespace twd {
namespace sim {

static const int SCREENS = 14;
static const char *const NAMES[SCREENS] = {"boot", "home",   "target", "count", "heat",  "sun",     "shower",
                                           "plan", "appointment", "probes", "mode",  "alert", "offline", "night"};
// Midnight (local time, UTC+1) of the sample day.
static const int64_t DAY = 1796169600 - 3600;
static const int UTC_OFFSET = 3600;

inline int64_t at(float hour) { return DAY + (int64_t) (hour * 3600.0f); }

// A 100 L tank at 39.5 C with 1.4 showers left, heating planned for 3:00.
inline void base(Dial &d, const char *morning, const char *evening) {
  Remote &r = d.r;
  r = Remote();
  r.liters = 56;
  r.shower_temp = 40.0f;
  r.mains_temp = 15.8f;
  r.usable_factor = 0.85f;
  r.outlet = 54;
  r.tank_temp = 39.5f;
  r.volume = 100;
  r.inlet = 16;
  r.lower_layer = 28;
  r.target = 52;
  r.cutoff = 63.6f;
  r.heater_power = 1475;
  r.actuator_power = 0;
  r.boost_default = 52;
  r.appt_liters = 55;
  r.appt_suggested = 50;
  r.appt_time_min = 6 * 60 + 30;
  r.boost_active = 0;
  r.at_risk = 0;
  r.heating = 0;
  r.mode = Mode::AUTO;
  r.actuator = Actuator::OFF;
  Plan &p = d.plan;
  p.clear();
  p.valid = true;
  p.next_heating = at(3);
  static const float GRID[7][3] = {{3, 4, 0.20f},        {4.75f, 5, 0.05f},    {14.75f, 15, 0.06f}, {15.5f, 16, 0.11f},
                                   {16.75f, 17, 0.07f}, {17.75f, 18, 0.08f}, {18.25f, 19, 0.33f}};
  for (const auto &g : GRID) p.heatings.push_back({at(g[0]), at(g[1]), (g[1] - g[0]) * 1.475f, g[2], false});
  p.heatings.push_back({at(21), at(22), 1.475f, 0.29f, true});
  p.blocks.push_back({morning, at(6.5f), 55, 48, false});
  p.blocks.push_back({evening, at(19), 143, 58, false});
  static const float SOLAR[8] = {0.372f, 0.204f, 0.904f, 1.476f, 1.436f, 1.068f, 0.736f, 0.232f};
  for (int i = 0; i < 8; i++) p.surplus.push_back({at(8 + i), SOLAR[i]});
}

// Puts the dial on screen `index`. `now` is the clock (ms) and is moved forward as needed.
inline void show(Dial &d, int index, uint32_t &now, const char *morning = "Morning", const char *evening = "Evening") {
  Config cfg = d.cfg;
  d = Dial();
  d.cfg = cfg;
  d.cfg.has_meter = true;
  d.cfg.has_appointment = true;
  d.cfg.screen_timeout_ms = 0;
  d.cfg.night_start_min = d.cfg.night_end_min = 0;
  d.set_time(true, at(1.55f), UTC_OFFSET);  // 1:33
  if (index == 0) {
    d.set_connected(false);
    d.tick(now);
    return;
  }
  d.set_connected(true);
  base(d, morning, evening);
  d.tick(now);
  now += d.cfg.boot_min_ms + 10;
  d.tick(now);
  switch (index) {
    case 2:
    case 3:
      d.on_turn(8, now);
      d.tick(now);
      if (index == 3) {
        now += 1100;
        d.tick(now);
        now += 1000;
        d.tick(now);
      }
      break;
    case 4:
      d.r.boost_active = 1;
      d.r.heating = 1;
      d.r.origin = Origin::BOOST;
      d.r.actuator = Actuator::ON;
      d.r.target = 60;
      d.r.tank_temp = 46;
      d.r.liters = 88;
      break;
    case 5:
      d.r.heating = 1;
      d.r.origin = Origin::SOLAR;
      d.r.actuator = Actuator::AUTOMATIC;
      d.r.actuator_power = 820;
      d.r.tank_temp = 48;
      d.r.liters = 76;
      break;
    case 6:
      d.set_meter(1000, now);
      d.set_meter(1012, now);
      d.r.liters = 44;
      d.r.outlet = 57;
      break;
    case 7:
    case 8:
    case 9:
    case 10:
      for (int i = 7; i <= index; i++) d.on_press(now);
      break;
    case 11:
      d.r.at_risk = 1;
      d.plan.risk = true;
      d.plan.risk_liters = 12;
      d.plan.risk_start = at(19);
      break;
    case 12:
      d.set_connected(false);
      d.local_outlet = 54;
      d.cfg.has_local_outlet = true;
      break;
    case 13:
      d.cfg.night_start_min = 22 * 60;
      d.cfg.night_end_min = 7 * 60;
      break;
    default:
      break;
  }
  Command c;
  while (d.pop_command(c)) {
  }
  d.pop_flash();
  d.tick(now);
}

// What TankWise would do with an order from the dial.
inline void obey(Dial &d, const Command &c) {
  switch (c.type) {
    case Cmd::BOOST:
      d.r.boost_active = 1;
      d.r.heating = 1;
      d.r.origin = Origin::BOOST;
      d.r.actuator = Actuator::ON;
      d.r.target = c.value;
      break;
    case Cmd::CANCEL_BOOST:
      d.r.boost_active = 0;
      d.r.heating = 0;
      d.r.origin = Origin::NONE;
      d.r.actuator = Actuator::OFF;
      break;
    case Cmd::SET_MODE:
      d.r.mode = c.mode;
      break;
    case Cmd::SET_LITERS:
      d.r.appt_liters = c.value;
      break;
    default:
      break;
  }
}

}  // namespace sim
}  // namespace twd
