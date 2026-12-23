// Unit tests of the behaviour (dial/twd_core.h) and of the renderer (dial/twd_render.h).
// Plain C++: c++ -std=c++17 -o test_core tests/test_core.cpp && ./test_core
#include <cstdio>
#include <string>
#include <vector>

#include "../dev/twd_sim.h"
#include "../dial/twd_render.h"

using namespace twd;

static int failures = 0, checks = 0;
#define CHECK(cond) \
  do { \
    checks++; \
    if (!(cond)) { \
      failures++; \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
  } while (0)
#define CHECK_EQ(a, b) \
  do { \
    checks++; \
    if (!((a) == (b))) { \
      failures++; \
      printf("FAIL %s:%d: %s == %s (got '%s')\n", __FILE__, __LINE__, #a, #b, text(a).c_str()); \
    } \
  } while (0)

static std::string text(const std::string &s) { return s; }
static std::string text(View v) { return std::to_string((int) v); }
template<typename T> static std::string text(T v) { return std::to_string(v); }

// A dial that has booted, is connected and shows the Rest screen at t = 4000 ms.
static Dial ready(uint32_t &now) {
  Dial d;
  d.cfg.has_appointment = true;
  d.cfg.appointment_name = "Morning";
  d.cfg.night_start_min = d.cfg.night_end_min = 0;
  d.set_time(true, sim::at(1.55f), sim::UTC_OFFSET);
  d.set_connected(true);
  sim::base(d, "Morning", "Evening");
  now = 1000;
  d.tick(now);
  now = 4000;
  d.tick(now);
  return d;
}
static std::vector<Command> commands(Dial &d) {
  std::vector<Command> out;
  Command c;
  while (d.pop_command(c)) out.push_back(c);
  return out;
}
static void run(Dial &d, uint32_t &now, uint32_t ms) {
  for (uint32_t end = now + ms; now < end;) {
    now += 50;
    d.tick(now);
  }
}

static void test_calculations() {
  uint32_t now;
  Dial d = ready(now);
  CHECK_EQ(d.num(d.showers_now(), 1), "1.4");
  CHECK_EQ(d.num(d.showers_at(60), 1), "3.9");
  CHECK_EQ(Dial::duration(d.minutes_to(60)), "1 h 37 min");
  CHECK_EQ(Dial::duration(60), "1 h");
  CHECK_EQ(Dial::duration(45), "45 min");
  CHECK_EQ(Dial::duration(NA), "--");
  d.cfg.decimal = ',';
  CHECK_EQ(d.num(1.44f, 1), "1,4");
  CHECK_EQ(d.num(NA, 1), "--");
  CHECK_EQ(d.num(-0.01f, 0), "0");
  float lo, hi;
  CHECK(d.target_range(lo, hi));
  CHECK_EQ(lo, 40.0f);  // mean 39.5 -> 40
  CHECK_EQ(hi, 63.0f);  // cut-off 63.6 rounded down
  d.r.tank_temp = 47.2f;
  CHECK(d.target_range(lo, hi));
  CHECK_EQ(lo, 48.0f);
  d.r.cutoff = NA;
  CHECK(!d.target_range(lo, hi));
  CHECK_EQ(d.clock(sim::at(3)), "3:00");
  CHECK_EQ(d.clock(sim::at(19.5f)), "19:30");
  CHECK_EQ(parse_time_of_day("06:30:00"), 390);
  CHECK_EQ(parse_time_of_day("unavailable"), -1);
  CHECK_EQ(parse_bool("on"), 1);
  CHECK_EQ(parse_bool("False"), 0);
  CHECK_EQ(parse_bool("unknown"), -1);
  CHECK(parse_mode("holiday") == Mode::HOLIDAY);
  CHECK(parse_mode("unavailable") == Mode::UNKNOWN);
}

static void test_boot() {
  Dial d;
  uint32_t now = 500;
  d.set_connected(false);
  d.tick(now);
  CHECK_EQ(d.view(), View::BOOT);
  CHECK_EQ(d.frame().status, "Connecting");
  // Connected and with data after 1 s: the logo still stays its 3 s
  now = 1500;
  d.set_connected(true);
  sim::base(d, "Morning", "Evening");
  d.tick(now);
  CHECK_EQ(d.view(), View::BOOT);
  now = 3400;
  d.tick(now);
  CHECK_EQ(d.view(), View::BOOT);
  now = 3500;
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);

  // Never connected: Offline after 15 s, and it recovers when the data arrives
  Dial e;
  now = 0;
  e.tick(now);
  run(e, now, 14900);
  CHECK_EQ(e.view(), View::BOOT);
  run(e, now, 200);
  CHECK_EQ(e.view(), View::OFFLINE);
  CHECK_EQ(e.frame().hero, "--");
  e.set_connected(true);
  e.tick(now);
  CHECK_EQ(e.view(), View::OFFLINE);  // Home Assistant is there, TankWise has said nothing yet
  sim::base(e, "Morning", "Evening");
  e.tick(now);
  CHECK_EQ(e.view(), View::HOME);
}

static void test_boost() {
  uint32_t now;
  Dial d = ready(now);
  commands(d);
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.view(), View::TARGET);
  CHECK_EQ(d.frame().hero, "53\xC2\xB0");  // the boost target of TankWise (52) plus one click
  d.on_turn(7, now);
  run(d, now, 1000);
  CHECK_EQ(d.view(), View::TARGET);
  run(d, now, 150);
  CHECK_EQ(d.view(), View::COUNT);
  CHECK_EQ(d.frame().top, "Starts in 3");
  run(d, now, 2800);
  CHECK_EQ(d.view(), View::COUNT);
  CHECK(commands(d).empty());  // nothing is sent during the countdown
  run(d, now, 300);
  auto sent = commands(d);
  CHECK_EQ(sent.size(), (size_t) 1);
  CHECK(sent[0].type == Cmd::BOOST);
  CHECK_EQ(sent[0].value, 60.0f);
  CHECK_EQ(d.view(), View::HEAT);  // shown while TankWise confirms
  CHECK_EQ(d.frame().top, "To 60\xC2\xB0");
  d.pop_flash();
  // TankWise confirms
  sim::obey(d, sent[0]);
  run(d, now, 100);
  CHECK(d.pop_flash() == Flash::CONFIRM);
  run(d, now, 6000);
  CHECK(commands(d).empty());  // sent once, never again
  CHECK_EQ(d.view(), View::HEAT);
  CHECK(d.frame().top_color == 0xFFFFFF);

  // A press during the boost cancels it
  d.on_press(now);
  sent = commands(d);
  CHECK_EQ(sent.size(), (size_t) 1);
  CHECK(sent[0].type == Cmd::CANCEL_BOOST);
  sim::obey(d, sent[0]);
  run(d, now, 100);
  CHECK_EQ(d.view(), View::HOME);
}

static void test_cancel_countdown() {
  uint32_t now;
  Dial d = ready(now);
  commands(d);
  d.on_turn(3, now);
  run(d, now, 2000);
  CHECK_EQ(d.view(), View::COUNT);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  run(d, now, 10000);
  CHECK(commands(d).empty());
}

static void test_not_confirmed() {
  uint32_t now;
  Dial d = ready(now);
  d.on_turn(3, now);
  run(d, now, 4200);
  CHECK_EQ(commands(d).size(), (size_t) 1);
  d.pop_flash();
  CHECK_EQ(d.view(), View::HEAT);
  run(d, now, 4800);
  CHECK_EQ(d.view(), View::HEAT);
  run(d, now, 300);  // 5 s without confirmation: back to what is really happening, with a notice
  CHECK_EQ(d.view(), View::HOME);
  CHECK_EQ(d.frame().top, "Not applied");
  CHECK(d.frame().top_color == 0xFFB020);
  CHECK(d.pop_flash() == Flash::ERROR);
  run(d, now, 4100);
  CHECK_EQ(d.frame().top, "Outlet 54\xC2\xB0");
  CHECK(commands(d).empty());

  // Refused by Home Assistant: the same, at once
  d.on_turn(3, now);
  run(d, now, 4200);
  commands(d);
  d.command_failed(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  CHECK_EQ(d.frame().top, "Not applied");
}

static void test_offline() {
  uint32_t now;
  Dial d = ready(now);
  commands(d);
  // The connection drops in the middle of the countdown
  d.on_turn(3, now);
  run(d, now, 2000);
  CHECK_EQ(d.view(), View::COUNT);
  d.set_connected(false);
  run(d, now, 5000);
  CHECK_EQ(d.view(), View::OFFLINE);
  CHECK(commands(d).empty());
  CHECK_EQ(d.frame().hero, "--");  // no value from before is shown as current
  CHECK_EQ(d.frame().top, "Offline");
  // Turning does nothing; pressing only shows the probes
  d.on_turn(5, now);
  d.tick(now);
  CHECK_EQ(d.view(), View::OFFLINE);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
  CHECK_EQ(d.frame().probe_outlet, "--");
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::OFFLINE);
  // Back on line: no late boost
  d.set_connected(true);
  sim::base(d, "Morning", "Evening");
  run(d, now, 10000);
  CHECK(commands(d).empty());
  CHECK_EQ(d.view(), View::HOME);

  // A boost waiting for its confirmation is forgotten too
  d.on_turn(3, now);
  run(d, now, 4200);
  commands(d);
  d.set_connected(false);
  d.set_connected(true);
  sim::base(d, "Morning", "Evening");
  run(d, now, 6000);
  CHECK_EQ(d.view(), View::HOME);
  CHECK_EQ(d.frame().top, "Outlet 54\xC2\xB0");
}

static void test_navigation() {
  uint32_t now;
  Dial d = ready(now);
  commands(d);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PLAN);
  auto sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::FETCH_PLAN);
  CHECK_EQ(d.frame().top, "Grid");
  CHECK_EQ(d.frame().hero, "3:00");
  CHECK_EQ(d.frame().sub, "1 h heating");
  CHECK_EQ(d.frame().foot, "0.20 \xE2\x82\xAC");
  d.on_turn(2, now);
  d.tick(now);
  CHECK_EQ(d.frame().top, "Slot Morning");
  CHECK_EQ(d.frame().hero, "6:30");
  CHECK_EQ(d.frame().sub, "55 liters");
  CHECK_EQ(d.frame().foot, "Reaches 48\xC2\xB0");
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().top, "Solar");
  CHECK_EQ(d.frame().hero, "8:00");
  CHECK_EQ(d.frame().sub, "until 16:00");
  CHECK_EQ(d.frame().foot, "6.4 kWh");

  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  CHECK_EQ(d.frame().top, "Morning 6:30");
  CHECK_EQ(d.frame().hero, "55");
  CHECK_EQ(d.frame().foot, "Suggested: 50");
  d.on_turn(2, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "65");
  CHECK_EQ(d.frame().sub, "1.6 showers");
  d.on_press(now);  // leaving saves, because it changed
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
  sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::SET_LITERS && sent[0].value == 65.0f);
  sim::obey(d, sent[0]);
  CHECK_EQ(d.frame().probe_outlet, "54\xC2\xB0");
  CHECK_EQ(d.frame().probe_bottom, "28\xC2\xB0");
  CHECK_EQ(d.frame().probe_inlet, "16\xC2\xB0");

  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::MODE);
  CHECK_EQ(d.frame().hero, "Auto");
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "Eco");
  CHECK_EQ(d.frame().sub, "Cheaper");
  d.on_turn(-2, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "Off");
  d.on_turn(2, now);
  d.on_press(now);  // leaving applies, because it changed
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::SET_MODE && sent[0].mode == Mode::ECO);

  // Leaving without a change sends nothing
  sim::obey(d, sent[0]);
  for (int i = 0; i < 5; i++) {
    d.on_press(now);
    d.tick(now);
    now += 200;
  }
  CHECK_EQ(d.view(), View::HOME);
  sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::FETCH_PLAN);

  // 15 s without touching anything: back to Rest, nothing saved
  d.on_press(now);
  d.on_press(now);
  d.on_turn(4, now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  commands(d);
  run(d, now, 14900);
  CHECK_EQ(d.view(), View::APPT);
  run(d, now, 200);
  CHECK_EQ(d.view(), View::HOME);
  CHECK(commands(d).empty());

  // Without an appointment the Appointment screen is skipped
  d.cfg.has_appointment = false;
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
}

static void test_shadow_and_off() {
  uint32_t now;
  Dial d = ready(now);
  d.r.mode = Mode::SHADOW;
  for (int i = 0; i < 4; i++) d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::MODE);
  CHECK_EQ(d.frame().hero, "Shadow");  // shown...
  CHECK_EQ(d.frame().scene.mode_index, -1);
  for (int i = 0; i < 5; i++) {  // ...but never offered by the ring
    d.on_turn(1, now);
    d.tick(now);
    CHECK(d.frame().hero != "Shadow");
  }
  // With TankWise off a boost is refused, so the ring does not offer one
  Dial e = ready(now);
  e.r.mode = Mode::OFF;
  e.pop_flash();
  e.on_turn(1, now);
  e.tick(now);
  CHECK_EQ(e.view(), View::HOME);
  CHECK(e.pop_flash() == Flash::LIMIT);
}

static void test_limits() {
  uint32_t now;
  Dial d = ready(now);
  d.on_turn(100, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "63\xC2\xB0");
  d.pop_flash();
  d.on_turn(1, now);  // against the end: a visible stop
  d.tick(now);
  CHECK_EQ(d.frame().hero, "63\xC2\xB0");
  CHECK(d.frame().scene.bump);
  CHECK(d.pop_flash() == Flash::LIMIT);
  run(d, now, 300);
  CHECK(!d.frame().scene.bump);
  d.on_turn(-100, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "40\xC2\xB0");
}

static void test_priorities() {
  uint32_t now;
  Dial d = ready(now);
  d.cfg.has_meter = true;
  d.cfg.screen_timeout_ms = 0;  // always on: this test is about which screen wins
  d.cfg.night_start_min = 22 * 60;
  d.cfg.night_end_min = 7 * 60;
  d.tick(now);
  CHECK_EQ(d.view(), View::NIGHT);
  CHECK_EQ(d.frame().top, "1:33");
  CHECK(d.frame().backlight == Backlight::NIGHT);
  d.r.heating = 1;
  d.r.origin = Origin::GRID;
  d.r.actuator = Actuator::ON;
  d.tick(now);
  CHECK_EQ(d.view(), View::HEAT);  // heating by the plan, from the grid
  d.on_press(now);                 // ...where a press navigates as usual
  d.tick(now);
  CHECK_EQ(d.view(), View::PLAN);
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.r.origin = Origin::SOLAR;
  d.tick(now);
  CHECK_EQ(d.view(), View::SUN);
  d.r.origin = Origin::NONE;
  d.r.heating = 0;
  d.r.actuator = Actuator::AUTOMATIC;
  d.r.actuator_power = 51;
  d.tick(now);
  CHECK_EQ(d.view(), View::SUN);  // automatic and more than 50 W is solar too
  d.r.at_risk = 1;
  d.tick(now);
  CHECK_EQ(d.view(), View::ALERT);
  CHECK_EQ(d.frame().hero, "--");  // the missing liters are not known yet
  d.set_meter(500, now);
  d.set_meter(503, now);
  d.tick(now);
  CHECK_EQ(d.view(), View::SHOWER);
  CHECK_EQ(d.frame().hero, "3");
  d.r.boost_active = 1;
  d.tick(now);
  CHECK_EQ(d.view(), View::HEAT);
  d.r.liters = NA;  // TankWise stops giving values
  d.tick(now);
  CHECK_EQ(d.view(), View::OFFLINE);
  // The shower ends a while after the meter stops
  d.r.liters = 56;
  d.r.boost_active = 0;
  run(d, now, 59000);
  CHECK_EQ(d.view(), View::SHOWER);
  run(d, now, 1500);
  CHECK_EQ(d.view(), View::ALERT);
  // An automatic screen never interrupts the user
  d.r.at_risk = 0;
  d.r.actuator_power = 0;
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PLAN);
  d.r.boost_active = 1;
  d.tick(now);
  CHECK_EQ(d.view(), View::PLAN);
}

static void test_unknown_values() {
  uint32_t now;
  Dial d = ready(now);
  d.r.outlet = NA;
  d.r.usable_factor = NA;
  d.plan.clear();
  d.tick(now);
  CHECK_EQ(d.frame().top, "Outlet --\xC2\xB0");
  CHECK_EQ(d.frame().hero, "1.4");
  CHECK_EQ(d.frame().foot, "Heat: --");
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().sub, "-- showers");
  d.on_press(now);
  d.r.liters = 0;  // a real zero is a zero
  d.tick(now);
  CHECK_EQ(d.frame().hero, "0.0");
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PLAN);
  CHECK_EQ(d.frame().hero, "--");
}

static void test_screen() {
  uint32_t now;
  Dial d = ready(now);
  d.cfg.screen_timeout_ms = 60000;
  d.set_display(true, now);
  commands(d);
  run(d, now, 59900);
  CHECK(d.awake());
  run(d, now, 200);
  CHECK(!d.awake());
  CHECK(d.frame().backlight == Backlight::OFF);
  CHECK(d.frame().led == 0u);
  // The first gesture only turns it on
  d.on_press(now);
  d.tick(now);
  CHECK(d.awake());
  CHECK_EQ(d.view(), View::HOME);
  CHECK(commands(d).empty());
  d.set_display(false, now);
  d.on_turn(3, now);
  d.tick(now);
  CHECK(d.awake());
  CHECK_EQ(d.view(), View::HOME);
  d.on_turn(1, now);  // the second one acts
  d.tick(now);
  CHECK_EQ(d.view(), View::TARGET);
  d.on_press(now);
  // The switch turned on again while on restarts the timeout (motion sensor)
  run(d, now, 50000);
  d.set_display(true, now);
  run(d, now, 50000);
  CHECK(d.awake());
  run(d, now, 10200);
  CHECK(!d.awake());
  // 0 = always on
  d.cfg.screen_timeout_ms = 0;
  d.set_display(true, now);
  run(d, now, 600000);
  CHECK(d.awake());
  // It does not turn off in the middle of a countdown
  d.cfg.screen_timeout_ms = 2000;
  d.on_turn(1, now);
  run(d, now, 3500);
  CHECK(d.awake());
  CHECK_EQ(d.view(), View::COUNT);
}

static void test_all_screens() {
  static const View EXPECTED[sim::SCREENS] = {View::BOOT,   View::HOME, View::TARGET, View::COUNT, View::HEAT,
                                              View::SUN,    View::SHOWER, View::PLAN, View::APPT,  View::PROBES,
                                              View::MODE,   View::ALERT, View::OFFLINE, View::NIGHT};
  for (int i = 0; i < sim::SCREENS; i++) {
    Dial d;
    uint32_t now = 1000;
    sim::show(d, i, now);
    CHECK_EQ(d.view(), EXPECTED[i]);
  }
}

static void test_renderer() {
  // The buffer sits between two guards: nothing may be drawn outside it
  static uint16_t memory[240 * 242];
  const uint16_t guard = 0xBEEF;
  for (int i = 0; i < 240; i++) memory[i] = memory[240 * 241 + i] = guard;
  for (int i = 0; i < sim::SCREENS; i++) {
    Dial d;
    Renderer ren;
    ren.begin(memory + 240, 240);
    uint32_t now = 1000;
    sim::show(d, i, now);
    Rect rects[24];
    int n = ren.update(d.frame().scene, now, rects, 24);
    CHECK(n == 1 && rects[0].x0 == 0 && rects[0].y0 == 0 && rects[0].x1 == 239 && rects[0].y1 == 239);
    int area = 0;
    for (int f = 0; f < 40; f++) {
      now += 50;
      d.tick(now);
      n = ren.update(d.frame().scene, now, rects, 24);
      CHECK(n <= 24);
      for (int k = 0; k < n; k++) {
        CHECK(rects[k].x0 >= 0 && rects[k].y0 >= 0 && rects[k].x1 <= 239 && rects[k].y1 <= 239);
        area += (rects[k].x1 - rects[k].x0 + 1) * (rects[k].y1 - rects[k].y0 + 1);
      }
    }
    area /= 40;
    View v = d.frame().view;
    // Still water: only the strip around the wave is redrawn (22 rows of 240)
    if (v == View::HOME || v == View::TARGET || v == View::APPT || v == View::PROBES || v == View::OFFLINE)
      CHECK(area <= 240 * 24);
    // Nothing moves on these: nothing is redrawn
    if (v == View::PLAN || v == View::MODE || v == View::NIGHT) CHECK_EQ(area, 0);
  }
  bool intact = true;
  for (int i = 0; i < 240; i++) intact = intact && memory[i] == guard && memory[240 * 241 + i] == guard;
  CHECK(intact);

  // The level moves smoothly: it is not there in one frame, and it gets there
  Dial d;
  Renderer ren;
  ren.begin(memory + 240, 240);
  uint32_t now = 1000;
  sim::show(d, 1, now);
  Rect rects[24];
  ren.update(d.frame().scene, now, rects, 24);
  float start = ren.level_y();
  d.on_turn(8, now);
  d.tick(now);
  now += 50;
  ren.update(d.frame().scene, now, rects, 24);  // new screen: redrawn whole, level kept
  now += 50;
  ren.update(d.frame().scene, now, rects, 24);
  float target = d.frame().scene.level * 240.0f;
  CHECK(ren.level_y() > start + 1.0f && ren.level_y() < target - 1.0f);
  for (int f = 0; f < 30; f++) {
    now += 50;
    ren.update(d.frame().scene, now, rects, 24);
  }
  CHECK(std::fabs(ren.level_y() - target) < 0.5f);
}

int main() {
  test_calculations();
  test_boot();
  test_boost();
  test_cancel_countdown();
  test_not_confirmed();
  test_offline();
  test_navigation();
  test_shadow_and_off();
  test_limits();
  test_priorities();
  test_unknown_values();
  test_screen();
  test_all_screens();
  test_renderer();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
