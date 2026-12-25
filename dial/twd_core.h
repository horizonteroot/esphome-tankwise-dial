// TankWise Dial and TankWise Knob: data model, calculations and behaviour.
//
// Plain C++17 with no ESPHome or LVGL dependency, so the same code runs on the device, in the
// SDL preview and in the unit tests (tests/test_core.cpp). Nothing here depends on the board:
// this file is shared by the two firmwares (see docs/shared-code.md).
//
// The YAML glue feeds it (values from Home Assistant, ring, press or tap, clock), calls tick()
// and reads back: the frame to show, the commands to send and the feedback (flashes for a
// board with lights, haptic events for a board with a vibration motor).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace twd {

inline bool ok(float v) { return !std::isnan(v); }
static const float NA = NAN;

enum class View : uint8_t {
  BOOT, HOME, TARGET, COUNT, HEAT, SUN, SHOWER, PLAN, APPT, PROBES, MODE, ALERT, OFFLINE, NIGHT
};
// The first five are offered on the Mode screen, in this order.
enum class Mode : uint8_t { AUTO, ECO, COMFORT, HOLIDAY, OFF, SHADOW, UNKNOWN };
enum class Origin : uint8_t { NONE, GRID, SOLAR, RESCUE, BOOST };
enum class Actuator : uint8_t { UNKNOWN, AUTOMATIC, MANUAL, ON, OFF, NONE };
enum class Cmd : uint8_t { BOOST, CANCEL_BOOST, SET_MODE, SET_LITERS, FETCH_PLAN };
enum class Flash : uint8_t { NONE, PRESS, CONFIRM, LIMIT, ERROR };
// What the hand should feel, always after something the user did. In order of importance:
// when two happen in the same frame, the later one in this list is the one that is kept.
enum class Haptic : uint8_t { NONE, STEP, TAP, LIMIT, CANCEL, CONFIRM, ERROR };
enum class Backlight : uint8_t { OFF, DAY, NIGHT };

static const int MODE_COUNT = 5;
static const uint32_t MODE_COLORS[MODE_COUNT] = {0x2FD3BE, 0x7BD65A, 0xFF9A3D, 0x5AA9FF, 0xA3ADBD};

inline Mode parse_mode(const char *s) {
  static const char *const NAMES[] = {"auto", "eco", "comfort", "holiday", "off", "shadow"};
  for (int i = 0; i < 6; i++)
    if (strcmp(s, NAMES[i]) == 0) return (Mode) i;
  return Mode::UNKNOWN;
}
inline const char *mode_option(Mode m) {
  static const char *const NAMES[] = {"auto", "eco", "comfort", "holiday", "off", "shadow", ""};
  return NAMES[(int) m];
}
inline Origin parse_origin(const char *s) {
  if (strcmp(s, "grid") == 0) return Origin::GRID;
  if (strcmp(s, "solar") == 0) return Origin::SOLAR;
  if (strcmp(s, "rescue") == 0) return Origin::RESCUE;
  if (strcmp(s, "boost") == 0) return Origin::BOOST;
  return Origin::NONE;
}
inline Actuator parse_actuator(const char *s) {
  if (strcmp(s, "automatic") == 0) return Actuator::AUTOMATIC;
  if (strcmp(s, "manual") == 0) return Actuator::MANUAL;
  if (strcmp(s, "on") == 0) return Actuator::ON;
  if (strcmp(s, "off") == 0) return Actuator::OFF;
  if (strcmp(s, "none") == 0) return Actuator::NONE;
  return Actuator::UNKNOWN;
}
// Home Assistant sends booleans as "on"/"off" (states) or "True"/"False" (attributes).
// Returns 1, 0 or -1 (unknown).
inline int parse_bool(const char *s) {
  if (strcmp(s, "on") == 0 || strcmp(s, "True") == 0 || strcmp(s, "true") == 0) return 1;
  if (strcmp(s, "off") == 0 || strcmp(s, "False") == 0 || strcmp(s, "false") == 0) return 0;
  return -1;
}
// "06:30:00" -> 390; anything else -> -1.
inline int parse_time_of_day(const char *s) {
  int h = 0, m = 0;
  if (sscanf(s, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return -1;
  return h * 60 + m;
}

// Texts of the screens. Filled from lang/<language>.yaml; "%s" marks where a value goes.
struct Strings {
  const char *connecting = "Connecting";
  const char *outlet_fmt = "Outlet %s\xC2\xB0";
  const char *showers = "showers";
  const char *next_heat_fmt = "Heat: %s";
  const char *heat_to = "Heat to";
  const char *n_showers_fmt = "%s showers";
  const char *starts_in_fmt = "Starts in %s";
  const char *press_cancel = "Press: cancel";
  const char *to_fmt = "To %s\xC2\xB0";
  const char *solar_heat = "Solar heat";
  const char *free_ = "Free";
  const char *shower = "Shower";
  const char *left_fmt = "%s left";
  const char *plan = "Plan";
  const char *grid = "Grid";
  const char *solar = "Solar";
  const char *rescue = "Rescue";
  const char *slot_fmt = "Slot %s";
  const char *heating_fmt = "%s heating";
  const char *liters_fmt = "%s liters";
  const char *reaches_fmt = "Reaches %s\xC2\xB0";
  const char *until_fmt = "until %s";
  const char *suggested_fmt = "Suggested: %s";
  const char *outlet = "Outlet";
  const char *bottom = "Bottom";
  const char *inlet = "Inlet";
  const char *mode = "Mode";
  const char *mode_names[6] = {"Auto", "Eco", "Comfort", "Holiday", "Off", "Shadow"};
  const char *mode_hints[6] = {"With margin", "Cheaper", "20% more", "Solar only", "TankWise idle",
                               "Watching only"};
  const char *press_select = "Press: select";
  const char *short_by = "Short by";
  const char *for_fmt = "for %s";
  const char *turn_heat = "Turn: heat";
  const char *offline = "Offline";
  const char *at_outlet = "at outlet";
  const char *read_only = "Read only";
  const char *ago_fmt = "%s ago";
  const char *not_applied = "Not applied";
};

struct Config {
  int shower_liters = 40;
  bool has_meter = false;
  bool has_appointment = false;
  const char *appointment_name = "";
  char decimal = '.';
  const char *currency = "\xE2\x82\xAC";
  uint32_t boot_min_ms = 3000;
  uint32_t boot_timeout_ms = 15000;
  uint32_t screen_timeout_ms = 60000;  // 0 = always on
  uint32_t shower_end_ms = 60000;      // the Shower screen ends this long after the meter stops
  int night_start_min = 22 * 60;       // equal start and end = no night
  int night_end_min = 7 * 60;
  bool has_local_outlet = false, has_local_bottom = false, has_local_inlet = false;
  // Without local probes: how long the Offline screen keeps showing the last outlet
  // temperature received, with its age. 0 = nothing from before is shown.
  uint32_t offline_hold_ms = 0;
  // The bottom reading of the Probes screen comes from Remote::bottom (an entity chosen by the
  // user) instead of the lower layer TankWise estimates.
  bool bottom_from_entity = false;
  Strings s;
};

// Everything that comes from TankWise through Home Assistant. Unknown = NaN / -1 / UNKNOWN.
struct Remote {
  float liters = NA, shower_temp = NA, mains_temp = NA, usable_factor = NA;
  float outlet = NA, tank_temp = NA, volume = NA, inlet = NA, lower_layer = NA, bottom = NA;
  float target = NA, cutoff = NA, heater_power = NA, actuator_power = NA, boost_default = NA;
  float appt_liters = NA, appt_suggested = NA;
  int appt_time_min = -1;
  int boost_active = -1, at_risk = -1, heating = -1;
  Mode mode = Mode::UNKNOWN;
  Origin origin = Origin::NONE;
  Actuator actuator = Actuator::UNKNOWN;
};

struct Heating { int64_t start, end; float kwh, cost; bool rescue; };
struct Block { std::string name; int64_t start; float liters, predicted; bool at_risk; };
struct Surplus { int64_t hour; float kwh; };

struct Plan {
  bool valid = false;
  int64_t next_heating = 0;  // 0 = none planned
  bool risk = false;
  float risk_liters = NA;
  int64_t risk_start = 0;
  std::vector<Heating> heatings;
  std::vector<Block> blocks;
  std::vector<Surplus> surplus;
  void clear() { *this = Plan(); }
};

struct PlanEvent {
  enum Kind : uint8_t { GRID, RESCUE, SLOT, SOLAR } kind;
  int64_t start, end;
  float a, b;  // GRID/RESCUE: cost. SLOT: liters, predicted temperature. SOLAR: kWh.
  std::string name;
};

struct Command { Cmd type; float value; Mode mode; };

// What the renderer draws behind the texts. Angles are degrees, clockwise from the top.
struct Seg { float a0, a1, width; uint32_t color; };
struct Scene {
  View view;
  bool water, gray, heating, drops, sun, rim, rim_fill, knob, count, plan, modes, alert, boot, bump, sel;
  float rim_a0, rim_a1, knob_a;
  uint32_t rim_color;
  Seg segs[40];
  int nsegs;
  float marks[8];
  int nmarks;
  float sel_a0, sel_a1;
  int mode_index;  // -1 = none highlighted
  // Animated values: not part of the static picture.
  float level;       // share of the height taken by hot water
  float count_frac;  // share of the countdown left
};

struct Frame {
  View view = View::BOOT;
  std::string top, hero, unit, sub, foot;
  int hero_size = 92;
  uint32_t ink = 0xFFFFFF, top_color = 0xFFFFFF;
  std::string probe_outlet, probe_bottom, probe_inlet, status;
  Scene scene;
  uint32_t led = 0;        // 0xRRGGBB
  float led_level = 1.0f;  // share of the configured brightness
  Backlight backlight = Backlight::DAY;
};

class Dial {
 public:
  Config cfg;
  Remote r;
  Plan plan;
  float local_outlet = NA, local_bottom = NA, local_inlet = NA;

  // ---------- inputs ----------

  void set_connected(bool connected) {
    if (connected_ && !connected) {
      // Nothing from Home Assistant can be trusted any more, and nothing may be sent later.
      r = Remote();
      plan.clear();
      pending_.active = false;
      commands_.clear();
      shower_active_ = false;
      meter_ = NA;
      if (user_ != View::PROBES) user_ = View::HOME;
    }
    connected_ = connected;
  }
  bool connected() const { return connected_; }
  // Connected to Home Assistant and TankWise is giving values.
  bool online() const { return connected_ && ok(r.liters); }

  void set_time(bool valid, int64_t epoch, int utc_offset_s) {
    time_valid_ = valid;
    epoch_ = epoch;
    utc_offset_ = utc_offset_s;
  }

  void set_meter(float liters, uint32_t now) {
    if (!cfg.has_meter || !connected_) return;
    if (ok(liters) && ok(meter_) && liters > meter_ + 0.05f && liters < meter_ + 500.0f) {
      if (!shower_active_) {
        shower_active_ = true;
        shower_start_ = meter_;
      }
      shower_last_ = now;
    }
    meter_ = liters;
  }

  void on_turn(int steps, uint32_t now) {
    if (display_failed_ || steps == 0 || wake_(now) || !booted_) return;
    int dir = steps > 0 ? 1 : -1;
    switch (user_) {
      case View::PLAN: {
        int n = (int) events_.size();
        if (n > 0) {
          plan_sel_ = ((plan_sel_ + steps) % n + n) % n;
          step_();
        }
        break;
      }
      case View::MODE:
        if (mode_sel_ < 0) mode_sel_ = steps > 0 ? -1 : 0;
        mode_sel_ = ((mode_sel_ + steps) % MODE_COUNT + MODE_COUNT) % MODE_COUNT;
        mode_dirty_ = true;
        step_();
        break;
      case View::APPT: {
        if (!ok(edit_liters_)) break;
        float v = std::max(0.0f, std::min(300.0f, edit_liters_ + 5.0f * steps));
        if (v == edit_liters_) {
          bump_(now);
          stop_(dir);
        } else {
          edit_dirty_ = true;
          step_();
        }
        edit_liters_ = v;
        break;
      }
      case View::PROBES:
        break;
      default: {  // idle, or already choosing a temperature
        if (!online()) {
          haptic_(Haptic::ERROR);
          break;
        }
        float lo, hi;
        if (!target_range(lo, hi) || effective_mode_() == Mode::OFF) {
          bump_(now);
          stop_(dir);
          break;
        }
        float from;
        if (user_ == View::TARGET || user_ == View::COUNT) {
          from = target_;
        } else if (boost_shown_() && ok(shown_target_())) {
          from = std::round(shown_target_());
        } else {
          from = ok(r.boost_default) ? std::round(r.boost_default) : lo;
          from = std::max(lo, std::min(hi, from));
        }
        float t = std::max(lo, std::min(hi, from + steps));
        if (t == from && (user_ == View::TARGET || user_ == View::COUNT)) bump_(now);
        if (t == from) {
          stop_(dir);
        } else {
          step_();
        }
        target_ = t;
        user_ = View::TARGET;
        last_turn_ = now;
        break;
      }
    }
  }

  void on_press(uint32_t now) {
    if (display_failed_ || wake_(now)) return;
    flash_(Flash::PRESS);
    if (!booted_) return;
    haptic_(Haptic::TAP);
    limit_dir_ = 0;
    switch (user_) {
      case View::TARGET:
      case View::COUNT:
        user_ = View::HOME;  // cancelled: nothing is sent
        haptic_(Haptic::CANCEL);
        break;
      case View::PLAN:
        if (cfg.has_appointment) {
          user_ = View::APPT;
          edit_liters_ = shown_appt_liters_();
          edit_dirty_ = false;
        } else {
          user_ = View::PROBES;
        }
        break;
      case View::APPT:
        // Only what the user chose is saved: a value that changed outside is never sent back.
        if (online() && edit_dirty_ && ok(edit_liters_) && ok(r.appt_liters) && edit_liters_ != shown_appt_liters_())
          send_(Cmd::SET_LITERS, edit_liters_, Mode::UNKNOWN, now);
        user_ = View::PROBES;
        break;
      case View::PROBES:
        if (!online()) {
          user_ = View::HOME;
        } else {
          user_ = View::MODE;
          Mode m = effective_mode_();
          mode_sel_ = (int) m < MODE_COUNT ? (int) m : -1;
          mode_dirty_ = false;
        }
        break;
      case View::MODE:
        if (online() && mode_dirty_ && mode_sel_ >= 0 && (Mode) mode_sel_ != effective_mode_())
          send_(Cmd::SET_MODE, 0, (Mode) mode_sel_, now);
        user_ = View::HOME;
        break;
      default:
        if (!online()) {
          if (cfg.offline_hold_ms > 0) {
            haptic_(Haptic::ERROR);  // no probes of its own: nothing else to see without connection
          } else {
            user_ = View::PROBES;  // read only: the probes are all there is to see
          }
        } else if (boost_shown_()) {
          send_(Cmd::CANCEL_BOOST, 0, Mode::UNKNOWN, now);
          haptic_(Haptic::CANCEL);
        } else {
          user_ = View::PLAN;
          plan_sel_ = 0;
          commands_.push_back({Cmd::FETCH_PLAN, 0, Mode::UNKNOWN});
        }
        break;
    }
  }

  // The "Display" switch. Turning it on while on restarts the timeout.
  void set_display(bool on, uint32_t now) {
    if (on) {
      awake_ = true;
      last_input_ = now;
    } else {
      sleep_();
    }
  }
  bool awake() const { return awake_; }

  // The screen cannot show anything: LVGL or the display did not start. Nobody can see what
  // a gesture would do, so from then on the ring and every tap or press are ignored and no
  // order is sent. Whatever was being chosen, counted down or waiting to be sent is dropped.
  // A screen that is merely off after its timeout is not this: the first gesture wakes it.
  void set_display_failed(bool failed) {
    if (failed && !display_failed_) {
      user_ = View::HOME;
      edit_dirty_ = mode_dirty_ = false;
      pending_.active = false;
      commands_.clear();
      bump_on_ = notice_on_ = false;
      limit_dir_ = 0;
      flash_pending_ = Flash::NONE;
      haptic_pending_ = Haptic::NONE;
    }
    display_failed_ = failed;
  }
  bool display_failed() const { return display_failed_; }

  // Home Assistant refused a command.
  void command_failed(uint32_t now) {
    if (pending_.active) fail_(now);
  }

  // ---------- clock ----------

  void tick(uint32_t now) {
    if (!started_) {
      started_ = true;
      boot_start_ = now;
      last_input_ = now;
    }
    if (!booted_) {
      uint32_t age = now - boot_start_;
      if ((age >= cfg.boot_min_ms && online()) || age >= cfg.boot_timeout_ms) booted_ = true;
    }
    if (!online() && (user_ == View::TARGET || user_ == View::COUNT || user_ == View::PLAN ||
                      user_ == View::APPT || user_ == View::MODE))
      user_ = View::HOME;
    if (user_ == View::TARGET && now - last_turn_ >= 1100) {
      user_ = View::COUNT;
      count_start_ = now;
    }
    if (user_ == View::COUNT && now - count_start_ >= 3000) {
      user_ = View::HOME;
      // Sent once, here, and only while connected.
      if (online()) send_(Cmd::BOOST, target_, Mode::UNKNOWN, now);
    }
    if (user_ != View::HOME && user_ != View::TARGET && user_ != View::COUNT && now - last_input_ >= 15000)
      user_ = View::HOME;  // back to rest without saving
    // Until the user turns the ring, an edit screen follows the value TankWise has: one that
    // changes outside is seen at once and is never overwritten by leaving the screen.
    if (user_ == View::APPT && !edit_dirty_) edit_liters_ = shown_appt_liters_();
    if (user_ == View::MODE && !mode_dirty_) {
      Mode m = effective_mode_();
      mode_sel_ = (int) m < MODE_COUNT ? (int) m : -1;
    }
    if (online() && ok(r.outlet)) {
      last_outlet_ = r.outlet;
      last_outlet_at_ = now;
      have_last_ = cfg.offline_hold_ms > 0;
    } else if (have_last_ && now - last_outlet_at_ >= cfg.offline_hold_ms) {
      have_last_ = false;  // too old to be worth showing
    }
    if (pending_.active) {
      if (confirmed_()) {
        pending_.active = false;
        flash_(Flash::CONFIRM);
        if (pending_.type != Cmd::CANCEL_BOOST) haptic_(Haptic::CONFIRM);
      } else if (now - pending_.since >= 5000) {
        fail_(now);
      }
    }
    if (shower_active_ && now - shower_last_ >= cfg.shower_end_ms) shower_active_ = false;
    if (awake_ && cfg.screen_timeout_ms > 0 && now - last_input_ >= cfg.screen_timeout_ms &&
        user_ != View::TARGET && user_ != View::COUNT)
      sleep_();
    if (bump_on_ && now - bump_since_ >= 160) bump_on_ = false;
    if (notice_on_ && now - notice_since_ >= 4000) notice_on_ = false;
    now_ = now;
    build_();
  }

  // ---------- outputs ----------

  const Frame &frame() const { return frame_; }
  bool pop_command(Command &c) {
    if (commands_.empty()) return false;
    c = commands_.front();
    commands_.erase(commands_.begin());
    return true;
  }
  Flash pop_flash() {
    Flash f = flash_pending_;
    flash_pending_ = Flash::NONE;
    return f;
  }
  Haptic pop_haptic() {
    Haptic h = haptic_pending_;
    haptic_pending_ = Haptic::NONE;
    return h;
  }
  const std::vector<PlanEvent> &events() const { return events_; }

  // ---------- calculations ----------

  std::string num(float v, int decimals) const {
    if (!ok(v)) return "--";
    char buf[24];
    snprintf(buf, sizeof(buf), "%.*f", decimals, (double) v);
    if (strcmp(buf, "-0") == 0 || strcmp(buf, "-0.0") == 0) memmove(buf, buf + 1, strlen(buf));
    for (char *p = buf; *p; p++)
      if (*p == '.') *p = cfg.decimal;
    return buf;
  }
  float showers_now() const { return ok(r.liters) ? r.liters / cfg.shower_liters : NA; }
  float showers_at(float t) const {
    float span = r.shower_temp - r.mains_temp;
    if (!ok(t) || !ok(r.volume) || !ok(r.usable_factor) || !ok(span) || span <= 0) return NA;
    return std::max(0.0f, r.volume * r.usable_factor * (t - r.mains_temp) / span / cfg.shower_liters);
  }
  float showers_full() const { return showers_at(r.cutoff); }
  float minutes_to(float t) const {
    if (!ok(t) || !ok(r.volume) || !ok(r.tank_temp) || !ok(r.heater_power) || r.heater_power <= 0) return NA;
    return std::max(0.0f, r.volume * 1.163f * (t - r.tank_temp) / r.heater_power * 60.0f);
  }
  static std::string duration(float minutes) {
    if (!ok(minutes)) return "--";
    int m = (int) std::lround(minutes);
    char buf[24];
    if (m >= 60 && m % 60 == 0) {
      snprintf(buf, sizeof(buf), "%d h", m / 60);
    } else if (m >= 60) {
      snprintf(buf, sizeof(buf), "%d h %d min", m / 60, m % 60);
    } else {
      snprintf(buf, sizeof(buf), "%d min", m);
    }
    return buf;
  }
  // The ring goes from 40 C, or the mean temperature if higher, to the cut-off rounded down.
  bool target_range(float &lo, float &hi) const {
    if (!ok(r.cutoff)) return false;
    lo = 40.0f;
    if (ok(r.tank_temp)) lo = std::max(lo, std::ceil(r.tank_temp));
    hi = std::floor(r.cutoff);
    return lo <= hi;
  }
  bool is_night() const {
    if (!time_valid_ || cfg.night_start_min == cfg.night_end_min) return false;
    int m = minute_of_day_(epoch_);
    if (cfg.night_start_min < cfg.night_end_min) return m >= cfg.night_start_min && m < cfg.night_end_min;
    return m >= cfg.night_start_min || m < cfg.night_end_min;
  }
  std::string clock(int64_t epoch) const {
    if (epoch <= 0) return "--";
    int m = minute_of_day_(epoch);
    char buf[12];
    snprintf(buf, sizeof(buf), "%d:%02d", m / 60, m % 60);
    return buf;
  }
  // Solar: origin "solar", or the actuator in automatic drawing more than 50 W.
  bool solar_heating() const {
    if (r.origin == Origin::SOLAR && r.heating == 1) return true;
    return r.actuator == Actuator::AUTOMATIC && ok(r.actuator_power) && r.actuator_power > 50.0f;
  }
  bool grid_heating() const { return r.heating == 1 && !solar_heating(); }

  View auto_view() const {
    if (!online()) return View::OFFLINE;
    if (boost_shown_()) return View::HEAT;
    if (shower_active_) return View::SHOWER;
    if (r.at_risk == 1) return View::ALERT;
    if (solar_heating()) return View::SUN;
    if (grid_heating()) return View::HEAT;
    if (is_night()) return View::NIGHT;
    return View::HOME;
  }
  View view() const {
    if (!booted_) return View::BOOT;
    return user_ != View::HOME ? user_ : auto_view();
  }

 protected:
  struct Pending { bool active = false; Cmd type; float value; Mode mode; uint32_t since; };

  int minute_of_day_(int64_t epoch) const {
    int64_t local = epoch + utc_offset_;
    return (int) (((local % 86400) + 86400) % 86400) / 60;
  }
  float hour_of_day_(int64_t epoch) const {
    int64_t local = epoch + utc_offset_;
    return (float) (((local % 86400) + 86400) % 86400) / 3600.0f;
  }
  bool wake_(uint32_t now) {
    last_input_ = now;
    if (awake_) return false;
    awake_ = true;  // the first gesture only turns the screen on
    return true;
  }
  void sleep_() {
    awake_ = false;
    user_ = View::HOME;
  }
  void bump_(uint32_t now) {
    bump_on_ = true;
    bump_since_ = now;
    flash_(Flash::LIMIT);
  }
  void flash_(Flash f) { flash_pending_ = f; }
  void haptic_(Haptic h) {
    if ((uint8_t) h > (uint8_t) haptic_pending_) haptic_pending_ = h;
  }
  // The ring moved something: one click, and the next stop is felt again.
  void step_() {
    limit_dir_ = 0;
    haptic_(Haptic::STEP);
  }
  // The ring is against a stop: felt once, until it is turned the other way.
  void stop_(int dir) {
    if (limit_dir_ == dir) return;
    limit_dir_ = dir;
    haptic_(Haptic::LIMIT);
  }
  void send_(Cmd type, float value, Mode mode, uint32_t now) {
    if (display_failed_) return;  // never blind
    commands_.push_back({type, value, mode});
    pending_.active = true;
    pending_.type = type;
    pending_.value = value;
    pending_.mode = mode;
    pending_.since = now;
  }
  void fail_(uint32_t now) {
    pending_.active = false;
    notice_on_ = true;
    notice_since_ = now;
    flash_(Flash::ERROR);
    haptic_(Haptic::ERROR);
  }
  bool confirmed_() const {
    switch (pending_.type) {
      case Cmd::BOOST: return r.boost_active == 1 && ok(r.target) && std::fabs(r.target - pending_.value) < 0.6f;
      case Cmd::CANCEL_BOOST: return r.boost_active == 0;
      case Cmd::SET_MODE: return r.mode == pending_.mode;
      case Cmd::SET_LITERS: return ok(r.appt_liters) && std::fabs(r.appt_liters - pending_.value) < 0.5f;
      default: return true;
    }
  }
  // While a command waits for its confirmation the screen shows what was asked for.
  bool boost_shown_() const {
    if (pending_.active && pending_.type == Cmd::BOOST) return true;
    if (pending_.active && pending_.type == Cmd::CANCEL_BOOST) return false;
    return r.boost_active == 1;
  }
  float shown_target_() const {
    return pending_.active && pending_.type == Cmd::BOOST ? pending_.value : r.target;
  }
  Mode effective_mode_() const {
    return pending_.active && pending_.type == Cmd::SET_MODE ? pending_.mode : r.mode;
  }
  float shown_appt_liters_() const {
    return pending_.active && pending_.type == Cmd::SET_LITERS ? pending_.value : r.appt_liters;
  }
  static std::string fmt_(const char *format, const std::string &value) {
    char buf[64];
    snprintf(buf, sizeof(buf), format, value.c_str());
    return buf;
  }
  std::string temp_(float v) const { return num(ok(v) ? std::round(v) : v, 0); }
  float scale_top_() const { return ok(r.cutoff) ? std::max(65.0f, std::ceil(r.cutoff)) : 65.0f; }
  float angle_(float t) const {
    float f = (t - 30.0f) / (scale_top_() - 30.0f);
    return -135.0f + 270.0f * std::max(0.0f, std::min(1.0f, f));
  }

  void build_events_() {
    events_.clear();
    if (!plan.valid || !time_valid_) return;
    int64_t from = epoch_, to = epoch_ + 86400;
    for (const auto &h : plan.heatings) {
      if (h.end <= from || h.start >= to) continue;
      events_.push_back({h.rescue ? PlanEvent::RESCUE : PlanEvent::GRID, h.start, h.end, h.cost, 0, ""});
    }
    for (const auto &b : plan.blocks) {
      if (b.start < from || b.start >= to) continue;
      events_.push_back({PlanEvent::SLOT, b.start, b.start + 1440, b.liters, b.predicted, b.name});
    }
    // Consecutive hours with surplus make one solar event.
    std::vector<Surplus> hours;
    for (const auto &s : plan.surplus)
      if (s.kwh > 0 && s.hour + 3600 > from && s.hour < to) hours.push_back(s);
    std::sort(hours.begin(), hours.end(), [](const Surplus &a, const Surplus &b) { return a.hour < b.hour; });
    for (size_t i = 0; i < hours.size();) {
      size_t j = i;
      float kwh = hours[i].kwh;
      while (j + 1 < hours.size() && hours[j + 1].hour == hours[j].hour + 3600) kwh += hours[++j].kwh;
      events_.push_back({PlanEvent::SOLAR, hours[i].hour, hours[j].hour + 3600, kwh, 0, ""});
      i = j + 1;
    }
    std::stable_sort(events_.begin(), events_.end(),
                     [](const PlanEvent &a, const PlanEvent &b) { return a.start < b.start; });
    if (plan_sel_ >= (int) events_.size()) plan_sel_ = 0;
  }

  void build_plan_scene_(Scene &sc) {
    int64_t from = epoch_, to = epoch_ + 86400;
    float top = 0;
    for (const auto &s : plan.surplus)
      if (s.hour + 3600 > from && s.hour < to) top = std::max(top, s.kwh);
    auto add = [&sc](float a0, float a1, float width, uint32_t color) {
      if (sc.nsegs < 40 && a1 > a0) sc.segs[sc.nsegs++] = {a0, a1, width, color};
    };
    for (const auto &s : plan.surplus) {
      if (s.kwh <= 0 || top <= 0 || s.hour + 3600 <= from || s.hour >= to) continue;
      float a = std::floor(hour_of_day_(s.hour)) * 15.0f;
      add(a + 0.6f, a + 14.4f, 3.0f + 11.0f * s.kwh / top, 0xFFD24A);
    }
    for (const auto &h : plan.heatings) {
      if (h.end <= from || h.start >= to) continue;
      int64_t s = std::max(h.start, from), e = std::min(h.end, to);
      float a0 = hour_of_day_(s) * 15.0f;
      add(a0, a0 + (float) (e - s) / 240.0f, 16.0f, h.rescue ? 0xFF4D6D : 0xFF6A1F);
    }
    for (const auto &b : plan.blocks)
      if (b.start >= from && b.start < to && sc.nmarks < 8) sc.marks[sc.nmarks++] = hour_of_day_(b.start) * 15.0f;
    if (!events_.empty()) {
      const PlanEvent &e = events_[plan_sel_];
      int64_t s = std::max(e.start, from), en = std::min(e.end, to);
      sc.sel = true;
      sc.sel_a0 = hour_of_day_(s) * 15.0f;
      sc.sel_a1 = sc.sel_a0 + std::max(4.0f, (float) (en - s) / 240.0f);
    }
  }

  void build_() {
    const Strings &s = cfg.s;
    Frame f;
    View v = view();
    f.view = v;
    Scene &sc = f.scene;
    memset((void *) &sc, 0, sizeof(sc));
    sc.view = v;
    sc.mode_index = -1;
    sc.rim_color = 0xFFB020;

    float now_showers = showers_now();
    float full = showers_full();
    float share = ok(now_showers) && ok(full) && full > 0 ? now_showers / full : NA;
    std::string showers_text = num(now_showers, 1);

    switch (v) {
      case View::BOOT:
        sc.boot = true;
        f.status = (now_ - boot_start_ >= cfg.boot_timeout_ms) ? s.offline : s.connecting;
        f.led = 0x3D8BFF;
        break;
      case View::HOME:
        sc.water = sc.rim = true;
        // The knob rests on the temperature TankWise is heating to, or will heat to next
        sc.knob = ok(r.target);
        sc.knob_a = angle_(r.target);
        f.top = fmt_(s.outlet_fmt, temp_(r.outlet));
        f.hero = showers_text;
        f.sub = s.showers;
        f.foot = fmt_(s.next_heat_fmt, plan.valid && time_valid_ ? clock(plan.next_heating) : "--");
        f.led = 0xE8661E;
        f.led_level = 0.35f;
        break;
      case View::TARGET:
      case View::COUNT: {
        sc.water = true;
        float at = showers_at(target_);
        if (ok(at) && ok(full) && full > 0) share = at / full;
        if (v == View::TARGET) {
          sc.rim = sc.rim_fill = sc.knob = true;
          sc.rim_a1 = sc.knob_a = angle_(target_);
          sc.rim_a0 = ok(r.tank_temp) ? std::min(angle_(r.tank_temp), sc.rim_a1) : sc.rim_a1;
          sc.bump = bump_on_;
          f.top = s.heat_to;
          f.foot = duration(minutes_to(target_));
          f.led = 0xFFB020;
        } else {
          sc.count = true;
          uint32_t age = now_ - count_start_;
          sc.count_frac = 1.0f - std::min(1.0f, age / 3000.0f);
          f.top = fmt_(s.starts_in_fmt, num(3.0f - (float) std::min<uint32_t>(2, age / 1000), 0));
          f.foot = s.press_cancel;
          f.led = 0xFFFFFF;
        }
        f.hero = temp_(target_) + "\xC2\xB0";
        f.sub = fmt_(s.n_showers_fmt, num(at, 1));
        break;
      }
      case View::HEAT: {
        float t = shown_target_();
        sc.water = sc.heating = sc.rim = sc.rim_fill = true;
        sc.knob = ok(t);
        sc.rim_a1 = sc.knob_a = angle_(t);
        sc.rim_a0 = ok(r.tank_temp) ? std::min(angle_(r.tank_temp), sc.rim_a1) : sc.rim_a1;
        if (!ok(t)) sc.rim_fill = false;
        f.top = fmt_(s.to_fmt, temp_(t));
        f.hero = showers_text;
        f.sub = s.showers;
        f.foot = duration(minutes_to(t));
        f.led = 0xFF5A14;
        break;
      }
      case View::SUN:
        sc.water = sc.sun = true;
        f.top = s.solar_heat;
        f.hero = num(r.actuator_power, 0);
        f.unit = "W";
        f.hero_size = 70;
        f.sub = fmt_(s.n_showers_fmt, showers_text);
        f.foot = s.free_;
        f.led = 0xFFD24A;
        break;
      case View::SHOWER:
        sc.water = sc.drops = true;
        f.top = s.shower;
        f.hero = num(ok(meter_) && ok(shower_start_) ? meter_ - shower_start_ : NA, 0);
        f.unit = "L";
        f.sub = fmt_(s.outlet_fmt, temp_(r.outlet));
        f.foot = fmt_(s.left_fmt, showers_text);
        f.led = 0x2F9BE8;
        break;
      case View::PLAN: {
        build_events_();
        sc.plan = true;
        if (time_valid_ && plan.valid) build_plan_scene_(sc);
        f.hero_size = 66;
        f.led = 0x5B6F92;
        if (events_.empty()) {
          f.top = s.plan;
          f.hero = "--";
          break;
        }
        const PlanEvent &e = events_[plan_sel_];
        f.hero = clock(e.start);
        switch (e.kind) {
          case PlanEvent::GRID:
          case PlanEvent::RESCUE:
            f.top = e.kind == PlanEvent::GRID ? s.grid : s.rescue;
            f.sub = fmt_(s.heating_fmt, duration((float) (e.end - e.start) / 60.0f));
            f.foot = num(e.a, 2) + " " + cfg.currency;
            break;
          case PlanEvent::SLOT:
            f.top = fmt_(s.slot_fmt, e.name);
            f.sub = fmt_(s.liters_fmt, num(e.a, 0));
            f.foot = fmt_(s.reaches_fmt, temp_(e.b));
            break;
          case PlanEvent::SOLAR:
            f.top = s.solar;
            f.sub = fmt_(s.until_fmt, clock(e.end));
            f.foot = num(e.a, 1) + " kWh";
            break;
        }
        break;
      }
      case View::APPT: {
        float l = edit_liters_;
        sc.water = sc.rim = sc.rim_fill = sc.knob = ok(l);
        sc.water = true;
        sc.rim = true;
        sc.rim_color = 0x4FC3FF;
        sc.rim_a0 = -135.0f;
        sc.rim_a1 = sc.knob_a = -135.0f + 270.0f * std::min(1.0f, (ok(l) ? l : 0) / (l > 150.0f ? 300.0f : 150.0f));
        sc.bump = bump_on_;
        if (ok(l) && ok(full) && full > 0) share = l / cfg.shower_liters / full;
        f.top = cfg.appointment_name;
        if (r.appt_time_min >= 0) {
          char buf[24];
          snprintf(buf, sizeof(buf), " %d:%02d", r.appt_time_min / 60, r.appt_time_min % 60);
          f.top += buf;
        }
        f.hero = num(l, 0);
        f.unit = "L";
        f.sub = fmt_(s.n_showers_fmt, num(ok(l) ? l / cfg.shower_liters : NA, 1));
        f.foot = fmt_(s.suggested_fmt, num(r.appt_suggested, 0));
        f.led = 0x2F9BE8;
        break;
      }
      case View::PROBES: {
        sc.water = true;
        sc.gray = !online();
        auto deg = [this](float x) { return ok(x) ? temp_(x) + "\xC2\xB0" : std::string("--"); };
        f.probe_outlet = deg(cfg.has_local_outlet ? local_outlet : r.outlet);
        f.probe_bottom = deg(cfg.has_local_bottom ? local_bottom : cfg.bottom_from_entity ? r.bottom : r.lower_layer);
        f.probe_inlet = deg(cfg.has_local_inlet ? local_inlet : r.inlet);
        f.led = online() ? 0x2F9BE8 : 0;
        break;
      }
      case View::MODE: {
        sc.modes = true;
        sc.mode_index = mode_sel_;
        Mode m = mode_sel_ >= 0 ? (Mode) mode_sel_ : effective_mode_();
        f.top = s.mode;
        if (m == Mode::UNKNOWN) {
          f.hero = "--";
          f.hero_size = 56;
        } else {
          f.hero = s.mode_names[(int) m];
          f.hero_size = f.hero.size() > 8 ? 43 : 56;
          f.sub = s.mode_hints[(int) m];
        }
        f.foot = s.press_select;
        f.led = mode_sel_ >= 0 ? MODE_COLORS[mode_sel_] : 0x8A9099;
        break;
      }
      case View::ALERT:
        sc.alert = true;
        f.top = s.short_by;
        f.hero = num(plan.valid && plan.risk ? plan.risk_liters : NA, 0);
        f.unit = "L";
        f.sub = fmt_(s.for_fmt, plan.valid && plan.risk && time_valid_ ? clock(plan.risk_start) : "--");
        f.foot = s.turn_heat;
        f.led = 0xFFB020;
        break;
      case View::OFFLINE:
        sc.water = sc.gray = true;
        f.top = s.offline;
        f.hero = ok(cfg.has_local_outlet ? local_outlet : r.outlet)
                     ? temp_(cfg.has_local_outlet ? local_outlet : r.outlet) + "\xC2\xB0"
                     : "--";
        f.sub = s.at_outlet;
        f.foot = s.read_only;
        if (cfg.offline_hold_ms > 0) {
          // No local probes: the last value received and how old it is, or nothing
          f.hero = have_last_ ? temp_(last_outlet_) + "\xC2\xB0" : "--";
          f.foot.clear();
          if (have_last_) {
            uint32_t minutes = (now_ - last_outlet_at_) / 60000;
            f.foot = fmt_(s.ago_fmt, minutes < 1 ? std::string("<1 min") : duration((float) minutes));
          }
        }
        break;
      case View::NIGHT:
        f.top = time_valid_ ? clock(epoch_) : "--";
        f.hero = showers_text;
        f.sub = s.showers;
        f.ink = f.top_color = 0xA8653A;
        break;
    }
    if (ok(share)) level_ = std::max(0.08f, std::min(1.12f, share));
    sc.level = level_;
    if (notice_on_ && v != View::BOOT && v != View::PROBES) {
      f.top = s.not_applied;
      f.top_color = 0xFFB020;
    }
    f.backlight = !awake_ ? Backlight::OFF : (is_night() ? Backlight::NIGHT : Backlight::DAY);
    if (!awake_) f.led = 0;
    frame_ = f;
    memcpy((void *) &frame_.scene, (const void *) &f.scene, sizeof(Scene));
  }

  bool connected_ = false, time_valid_ = false, started_ = false, booted_ = false, awake_ = true;
  int64_t epoch_ = 0;
  int utc_offset_ = 0;
  uint32_t now_ = 0, boot_start_ = 0, last_input_ = 0, last_turn_ = 0, count_start_ = 0;
  View user_ = View::HOME;  // HOME = no user screen: the automatic one shows
  float target_ = NA, edit_liters_ = NA, level_ = 0.33f;
  int plan_sel_ = 0, mode_sel_ = -1;
  float meter_ = NA, shower_start_ = NA;
  bool shower_active_ = false;
  uint32_t shower_last_ = 0;
  bool bump_on_ = false, notice_on_ = false;
  bool edit_dirty_ = false, mode_dirty_ = false;  // the user turned the ring on an edit screen
  bool display_failed_ = false;                   // nothing can be shown: inputs are ignored
  int limit_dir_ = 0;                             // direction of the stop already felt
  float last_outlet_ = NA;
  uint32_t last_outlet_at_ = 0;
  bool have_last_ = false;
  Haptic haptic_pending_ = Haptic::NONE;
  uint32_t bump_since_ = 0, notice_since_ = 0;
  Pending pending_;
  std::vector<Command> commands_;
  std::vector<PlanEvent> events_;
  Flash flash_pending_ = Flash::NONE;
  Frame frame_;
};

inline Dial &dial() {
  static Dial instance;
  return instance;
}

}  // namespace twd
