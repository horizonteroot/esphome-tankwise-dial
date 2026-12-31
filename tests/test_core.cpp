// Unit tests of the behaviour (dial/twd_core.h) and of the renderer (dial/twd_render.h).
// Plain C++: c++ -std=c++17 -o test_core tests/test_core.cpp && ./test_core
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../dev/twd_sim.h"
#include "../dial/twd_leds.h"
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

static const int W = Renderer::W, H = Renderer::H;
static const int MAX_RECTS = 24;

static void test_renderer() {
  CHECK_EQ(W, 240);  // no twd_board.h here: the size of the design
  // The buffer sits between two guards: nothing may be drawn outside it
  static uint16_t memory[W * (H + 2)], reference[W * H];
  const uint16_t guard = 0xBEEF;
  for (int i = 0; i < W; i++) memory[i] = memory[W * (H + 1) + i] = guard;
  for (int i = 0; i < sim::SCREENS; i++) {
    Dial d;
    Renderer ren;
    ren.begin(memory + W, W);
    uint32_t now = 1000;
    sim::show(d, i, now);
    Rect rects[MAX_RECTS];
    int n = ren.update(d.frame().scene, now, rects, MAX_RECTS);
    CHECK(n == 1 && rects[0].x0 == 0 && rects[0].y0 == 0 && rects[0].x1 == W - 1 && rects[0].y1 == H - 1);
    int area = 0;
    for (int f = 0; f < 40; f++) {
      now += 50;
      d.tick(now);
      n = ren.update(d.frame().scene, now, rects, MAX_RECTS);
      CHECK(n <= MAX_RECTS);
      for (int k = 0; k < n; k++) {
        CHECK(rects[k].x0 >= 0 && rects[k].y0 >= 0 && rects[k].x1 <= W - 1 && rects[k].y1 <= H - 1);
        area += (rects[k].x1 - rects[k].x0 + 1) * (rects[k].y1 - rects[k].y0 + 1);
      }
    }
    area /= 40;
    View v = d.frame().view;
    // Still water: only the strip around the wave is redrawn (22 rows of 240)
    if (v == View::HOME || v == View::TARGET || v == View::APPT || v == View::PROBES || v == View::OFFLINE)
      CHECK(area <= W * 24);
    // Nothing moves on these: nothing is redrawn
    if (v == View::PLAN || v == View::MODE || v == View::NIGHT) CHECK_EQ(area, 0);
    // The logo and the countdown redraw a small part of their ring, never all of it
    if (v == View::BOOT) CHECK(area <= W * H / 8);
    if (v == View::COUNT) CHECK(area <= W * 24 + 2700);

    // What was redrawn piece by piece is the same picture as one drawn whole (once the
    // water level has stopped moving: a new picture starts with it in place)
    for (int f = 0; f < 40; f++) {
      now += 50;
      d.tick(now);
      ren.update(d.frame().scene, now, rects, MAX_RECTS);
    }
    Renderer whole;
    whole.begin(reference, W);
    whole.update(d.frame().scene, now, rects, MAX_RECTS);
    int wrong = 0;
    for (int p = 0; p < W * H; p++) wrong += memory[W + p] != reference[p];
    if (wrong) printf("screen %s: %d pixels differ\n", sim::NAMES[i], wrong);
    CHECK_EQ(wrong, 0);
  }
  bool intact = true;
  for (int i = 0; i < W; i++) intact = intact && memory[i] == guard && memory[W * (H + 1) + i] == guard;
  CHECK(intact);

  // The level moves smoothly: it is not there in one frame, and it gets there
  Dial d;
  Renderer ren;
  ren.begin(memory + W, W);
  uint32_t now = 1000;
  sim::show(d, 1, now);
  Rect rects[MAX_RECTS];
  ren.update(d.frame().scene, now, rects, MAX_RECTS);
  float start = ren.level_y();
  d.on_turn(8, now);
  d.tick(now);
  now += 50;
  ren.update(d.frame().scene, now, rects, MAX_RECTS);  // new screen: redrawn whole, level kept
  now += 50;
  ren.update(d.frame().scene, now, rects, MAX_RECTS);
  float target = d.frame().scene.level * H;
  CHECK(ren.level_y() > start + 1.0f && ren.level_y() < target - 1.0f);
  for (int f = 0; f < 30; f++) {
    now += 50;
    ren.update(d.frame().scene, now, rects, MAX_RECTS);
  }
  CHECK(std::fabs(ren.level_y() - target) < 0.5f);

  // One more click of the ring only moves the rim and the level: the top of the screen,
  // above the water, is left alone, and the result is still the picture drawn whole
  d.on_turn(1, now);
  d.tick(now);
  now += 50;
  int n = ren.update(d.frame().scene, now, rects, MAX_RECTS);
  int area = 0;
  for (int k = 0; k < n; k++) area += (rects[k].x1 - rects[k].x0 + 1) * (rects[k].y1 - rects[k].y0 + 1);
  CHECK(n > 1 && area < W * H * 3 / 4);
  for (int f = 0; f < 40; f++) {
    now += 50;
    d.on_turn(f < 10 ? 1 : (f < 20 ? -1 : 0), now);  // back and forth, against the stop too
    d.tick(now);
    ren.update(d.frame().scene, now, rects, MAX_RECTS);
  }
  Renderer whole;
  whole.begin(reference, W);
  whole.update(d.frame().scene, now, rects, MAX_RECTS);
  int wrong = 0;
  for (int p = 0; p < W * H; p++) wrong += memory[W + p] != reference[p];
  CHECK_EQ(wrong, 0);
}

// A value that changes outside while its screen is open is never overwritten in silence.
static void test_edit_conflict() {
  uint32_t now;
  Dial d = ready(now);
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  CHECK_EQ(d.frame().hero, "55");
  commands(d);
  // Changed from the other device before the ring is touched: it is seen at once...
  d.r.appt_liters = 70;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "70");
  CHECK_EQ(d.frame().sub, "1.8 showers");
  // ...and leaving the screen does not send the old value back
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
  CHECK(commands(d).empty());
  CHECK_EQ(d.r.appt_liters, 70.0f);
  // The user chooses 80 and the value changes outside meanwhile: what the user chose stays
  // on the screen, and it wins when it is saved
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  commands(d);
  d.on_turn(2, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "80");
  d.r.appt_liters = 100;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "80");
  d.on_press(now);
  d.tick(now);
  auto sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::SET_LITERS && sent[0].value == 80.0f);
  sim::obey(d, sent[0]);
  run(d, now, 100);
  // Chosen, then abandoned (15 s without touching anything): nothing is sent, and the next
  // time the screen shows what TankWise has, not what was left half chosen
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  commands(d);
  d.on_turn(3, now);
  d.r.appt_liters = 120;
  run(d, now, 15100);
  CHECK_EQ(d.view(), View::HOME);
  CHECK(commands(d).empty());
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "120");
  // Turned and turned back to the value TankWise has: there is nothing to save
  d.on_turn(1, now);
  d.on_turn(-1, now);
  d.on_press(now);
  d.tick(now);
  commands(d);

  // The mode, in the same way
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::MODE);
  CHECK_EQ(d.frame().hero, "Auto");
  d.r.mode = Mode::ECO;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "Eco");
  CHECK_EQ(d.frame().scene.mode_index, 1);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  CHECK(commands(d).empty());
  CHECK(d.r.mode == Mode::ECO);
  for (int i = 0; i < 4; i++) d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::MODE);
  commands(d);
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "Comfort");
  d.r.mode = Mode::HOLIDAY;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "Comfort");
  d.on_press(now);
  d.tick(now);
  sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::SET_MODE && sent[0].mode == Mode::COMFORT);
  sim::obey(d, sent[0]);
  run(d, now, 100);

  // The temperature: a boost started elsewhere during the countdown does not change what
  // the user chose, and the user's order is the one that is sent
  d.on_turn(4, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "56\xC2\xB0");
  d.r.boost_active = 1;
  d.r.target = 45;
  run(d, now, 2000);
  CHECK_EQ(d.view(), View::COUNT);
  CHECK_EQ(d.frame().hero, "56\xC2\xB0");
  run(d, now, 2200);
  sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::BOOST && sent[0].value == 56.0f);
}

// An appointment whose value arrives after its screen was opened is shown when it arrives.
static void test_appointment_arrives_late() {
  uint32_t now;
  Dial d = ready(now);
  d.r.appt_liters = NA;
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::APPT);
  CHECK_EQ(d.frame().hero, "--");
  commands(d);
  // Nothing to turn yet
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "--");
  // The value arrives with the screen open
  d.r.appt_liters = 55;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "55");
  CHECK_EQ(d.frame().sub, "1.4 showers");
  // From then on it is edited as usual
  d.on_turn(1, now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "60");
  d.on_press(now);
  d.tick(now);
  auto sent = commands(d);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::SET_LITERS && sent[0].value == 60.0f);
  // Arrived late and left untouched: nothing is sent
  if (!sent.empty()) sim::obey(d, sent[0]);
  run(d, now, 100);
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  commands(d);
  d.r.appt_liters = NA;
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.frame().hero, "--");
  commands(d);
  d.r.appt_liters = 60;
  d.tick(now);
  CHECK_EQ(d.frame().hero, "60");
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
  CHECK(commands(d).empty());
}

// What only the knob has stays off here: the Offline screen keeps to the local probes, the
// bottom temperature never comes from an entity, and nothing is shown from before.
static void test_knob_only_features_off() {
  Dial fresh;
  CHECK_EQ(fresh.cfg.offline_hold_ms, 0u);
  CHECK(!fresh.cfg.bottom_from_entity);

  uint32_t now;
  Dial d = ready(now);
  d.r.bottom = 99;  // nothing feeds it in this firmware; if something did, it is not shown
  d.on_press(now);
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
  CHECK_EQ(d.frame().probe_bottom, "28\xC2\xB0");
  d.on_press(now);
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);

  // Without connection and without a local outlet probe: no reading from before, no age
  d.set_connected(false);
  run(d, now, 5000);
  CHECK_EQ(d.view(), View::OFFLINE);
  CHECK_EQ(d.frame().hero, "--");
  CHECK(d.frame().foot.find("ago") == std::string::npos);
  // The press still opens the probes, which is all there is to see
  d.on_press(now);
  d.tick(now);
  CHECK_EQ(d.view(), View::PROBES);
}

// Without a screen nothing is ordered: when nothing can be shown, the ring and every tap or
// press are ignored, and whatever was being chosen or was waiting to be sent is dropped.
static void test_display_failed() {
  uint32_t now;
  Dial fine = ready(now);
  CHECK(!fine.display_failed());

  // It fails in the middle of a countdown: the boost is never sent
  Dial d = ready(now);
  commands(d);
  d.on_turn(3, now);
  run(d, now, 2000);
  CHECK_EQ(d.view(), View::COUNT);
  d.set_display_failed(true);
  CHECK(d.display_failed());
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  run(d, now, 6000);
  CHECK(commands(d).empty());
  d.pop_flash();
  d.pop_haptic();
  // Turning does nothing, however long one waits
  d.on_turn(4, now);
  d.tick(now);
  CHECK_EQ(d.view(), View::HOME);
  run(d, now, 6000);
  CHECK(commands(d).empty());
  // Pressing or tapping does nothing: no screen changes, not even the plan is asked for
  for (int i = 0; i < 6; i++) {
    d.on_press(now);
    d.tick(now);
    CHECK_EQ(d.view(), View::HOME);
    now += 200;
  }
  CHECK(commands(d).empty());
  // Nothing to feel and nothing to light up
  CHECK(d.pop_haptic() == Haptic::NONE);
  CHECK(d.pop_flash() == Flash::NONE);
  // What TankWise says is still followed: only the gestures are dead
  d.r.outlet = 60;
  d.tick(now);
  CHECK_EQ(d.frame().top, "Outlet 60\xC2\xB0");
  CHECK(d.online());

  // An edit half done is dropped, and leaving its screen saves nothing
  Dial e = ready(now);
  e.on_press(now);
  e.on_press(now);
  e.on_turn(2, now);
  e.tick(now);
  CHECK_EQ(e.view(), View::APPT);
  CHECK_EQ(e.frame().hero, "65");
  commands(e);
  e.set_display_failed(true);
  e.on_press(now);
  run(e, now, 6000);
  CHECK_EQ(e.view(), View::HOME);
  CHECK(commands(e).empty());
  CHECK_EQ(e.r.appt_liters, 55.0f);
  Dial m = ready(now);
  for (int i = 0; i < 4; i++) m.on_press(now);
  m.on_turn(1, now);
  m.tick(now);
  CHECK_EQ(m.view(), View::MODE);
  commands(m);
  m.set_display_failed(true);
  m.on_press(now);
  run(m, now, 6000);
  CHECK(commands(m).empty());
  CHECK(m.r.mode == Mode::AUTO);

  // An order still in the queue is dropped too, and is not reported as failed later
  Dial q = ready(now);
  commands(q);
  q.on_turn(3, now);
  run(q, now, 4150);
  q.pop_flash();
  q.pop_haptic();
  q.set_display_failed(true);
  CHECK(commands(q).empty());
  run(q, now, 6000);
  CHECK(q.pop_flash() == Flash::NONE);
  CHECK(q.pop_haptic() == Haptic::NONE);
  CHECK(q.frame().top.find("Not applied") == std::string::npos);

  // A screen that is off after its timeout is not a failure: the first gesture turns it
  // on and the next one counts, as always
  Dial s = ready(now);
  s.cfg.screen_timeout_ms = 10000;
  run(s, now, 10100);
  CHECK(!s.awake());
  CHECK(!s.display_failed());
  commands(s);
  s.on_turn(1, now);
  CHECK(s.awake());
  s.tick(now);
  CHECK_EQ(s.view(), View::HOME);
  s.on_turn(3, now);
  run(s, now, 4200);
  auto sent = commands(s);
  CHECK(sent.size() == 1 && sent[0].type == Cmd::BOOST);
  // Failed while off: a gesture does not even turn it on
  Dial z = ready(now);
  z.cfg.screen_timeout_ms = 10000;
  run(z, now, 10100);
  CHECK(!z.awake());
  z.set_display_failed(true);
  z.on_press(now);
  z.on_turn(2, now);
  run(z, now, 6000);
  CHECK(!z.awake());
  CHECK(commands(z).empty());
}

// ---------- LEDs (dial/twd_leds.h) ----------

struct Lamp {
  Leds leds;
  Dial d;
  uint32_t now;
  Lamp() : d(ready(now)) { leds.tick(d, now); }
  void run(uint32_t ms) {
    for (uint32_t end = now + ms; now < end;) {
      now += 50;
      d.tick(now);
      leds.tick(d, now);
    }
  }
  // Blinks in a stretch of time, counted as the brightness going up through the middle; and
  // the biggest jump between two frames.
  int blinks(uint32_t ms, float &jump) {
    int n = 0;
    jump = 0;
    float before = leds.level();
    for (uint32_t end = now + ms; now < end;) {
      run(50);
      if (before < 0.5f && leds.level() >= 0.5f) n++;
      jump = std::max(jump, std::fabs(leds.level() - before));
      before = leds.level();
    }
    return n;
  }
  bool dark() const {
    for (int i = 0; i < Leds::COUNT; i++) {
      uint8_t r, g, b;
      leds.pixel(i, r, g, b);
      if (r || g || b) return false;
    }
    return true;
  }
};
static bool near(Rgb a, uint32_t hex, float by = 0.03f) {
  Rgb b = rgb(hex);
  return std::fabs(a.r - b.r) < by && std::fabs(a.g - b.g) < by && std::fabs(a.b - b.b) < by;
}

static void test_led_states() {
  Lamp l;
  float jump;
  CHECK(l.leds.state() == Leds::State::STEADY);
  l.run(1000);
  CHECK_EQ(l.blinks(5000, jump), 0);
  CHECK(jump < 0.001f);
  CHECK(!l.dark());
  // Grid with a plain relay (no power reading): one blink per second, smooth
  l.d.r.heating = 1;
  l.d.r.origin = Origin::GRID;
  l.d.r.actuator = Actuator::ON;
  l.d.r.actuator_power = NA;
  l.run(1000);
  CHECK(l.leds.state() == Leds::State::GRID);
  CHECK(near(l.leds.color(), Leds::GRID_COLOR));
  CHECK_EQ(l.blinks(10000, jump), 10);
  CHECK(jump < 0.17f);
  // Half power, half the speed; the diverter in manual
  l.d.r.actuator = Actuator::MANUAL;
  l.d.r.heater_power = 1500;
  l.d.r.actuator_power = 750;
  CHECK_EQ(l.blinks(20000, jump), 10);
  // Hardly any power: one blink every 5 s, not every 15
  l.d.r.actuator_power = 100;
  l.run(50);
  CHECK(std::fabs(l.leds.rate() - 0.2f) < 0.001f);
  // A reading below what counts as heating is still the slowest blink, never the fastest
  l.d.r.actuator_power = 20;
  l.run(50);
  CHECK(l.leds.state() == Leds::State::GRID);
  CHECK(std::fabs(l.leds.rate() - 0.2f) < 0.001f);
  l.d.r.actuator_power = 0;
  CHECK_EQ(l.blinks(20000, jump), 4);
  // The power not learned yet: one per second
  l.d.r.heater_power = NA;
  l.d.r.actuator_power = 100;
  l.run(50);
  CHECK(std::fabs(l.leds.rate() - 1.0f) < 0.001f);
  l.d.r.heater_power = 1500;
  // More than the learned power is not faster than one per second
  l.d.r.actuator_power = 1700;
  l.run(50);
  CHECK(std::fabs(l.leds.rate() - 1.0f) < 0.001f);
  // Surplus only: yellow, also at the speed of the power
  l.d.r.heating = 0;
  l.d.r.origin = Origin::NONE;
  l.d.r.actuator = Actuator::AUTOMATIC;
  l.d.r.actuator_power = 750;
  l.run(1000);
  CHECK(l.leds.state() == Leds::State::SOLAR);
  CHECK(near(l.leds.color(), Leds::SOLAR_COLOR));
  CHECK(std::fabs(l.leds.rate() - 0.5f) < 0.001f);
  l.d.r.heating = 1;
  l.d.r.origin = Origin::SOLAR;
  l.run(50);
  CHECK(l.leds.state() == Leds::State::SOLAR);
  // The regulator in automatic, but TankWise says it is paying for it: not solar only
  for (Origin o : {Origin::GRID, Origin::RESCUE, Origin::BOOST}) {
    l.d.r.origin = o;
    l.run(50);
    CHECK(l.leds.state() == Leds::State::GRID);
  }
}

static void test_led_temperature() {
  CHECK(near(Leds::temperature_color(1.0f), Leds::GRID_COLOR));
  CHECK(near(Leds::temperature_color(2.0f), Leds::GRID_COLOR));
  Rgb cold = Leds::temperature_color(0), middle = Leds::temperature_color(0.55f);
  CHECK(cold.b > 0.9f && cold.r < 0.2f);
  CHECK(middle.g > middle.b && middle.g > middle.r);
  CHECK(near(Leds::temperature_color(-1), 0x1A80FF));
  // No jump of colour anywhere on the scale
  Rgb last = cold;
  for (int i = 1; i <= 1000; i++) {
    Rgb c = Leds::temperature_color(i / 1000.0f);
    CHECK(std::fabs(c.r - last.r) < 0.02f && std::fabs(c.g - last.g) < 0.02f && std::fabs(c.b - last.b) < 0.02f);
    last = c;
  }
  Lamp l;
  l.d.r.cutoff = 65.6f;
  l.d.r.tank_temp = 65.6f;
  l.run(2000);
  CHECK(near(l.leds.color(), Leds::GRID_COLOR));
  l.d.r.tank_temp = 38;
  l.run(2000);
  CHECK(l.leds.color().b > 0.9f && l.leds.color().r < 0.2f);
  // Temperature unknown: no light instead of a wrong one
  l.d.r.tank_temp = NA;
  l.run(2000);
  CHECK(l.leds.state() == Leds::State::OFF);
  CHECK(l.dark());
}

static void test_led_water() {
  Lamp l;
  float jump;
  l.leds.set_meter(1000, l.now);
  l.run(50);
  CHECK(l.leds.state() == Leds::State::STEADY);  // the first reading is only the reference
  l.d.r.heating = 1;
  l.d.r.origin = Origin::GRID;
  l.d.r.heater_power = 1500;
  l.d.r.actuator_power = 300;
  l.run(1000);
  // Water wins over heating, and does not follow the power
  l.leds.set_meter(1001, l.now);
  l.run(1000);
  CHECK(l.leds.state() == Leds::State::WATER);
  CHECK(near(l.leds.color(), Leds::WATER_COLOR));
  CHECK_EQ(l.blinks(10000, jump), 10);
  CHECK(jump < 0.17f);
  // One liter every 30 s (two updates of the meter) is still water running
  for (int i = 2; i < 6; i++) {
    l.leds.set_meter(1000 + i, l.now);
    for (int t = 0; t < 30; t++) {
      l.run(1000);
      CHECK(l.leds.state() == Leds::State::WATER);
    }
  }
  l.run(4900);
  CHECK(l.leds.state() == Leds::State::WATER);
  l.run(200);
  CHECK(l.leds.state() == Leds::State::GRID);  // and back to what it was doing
  // The same total again, a meter that restarts from 0, and an unknown value are not water
  l.leds.set_meter(1005, l.now);
  l.leds.set_meter(NA, l.now);
  l.leds.set_meter(1005, l.now);
  l.leds.set_meter(0, l.now);
  l.leds.set_meter(1005, l.now);
  l.run(50);
  CHECK(l.leds.state() == Leds::State::GRID);
  // Neither are the liters that ran while the meter was unknown
  l.leds.set_meter(NA, l.now);
  l.leds.set_meter(1030, l.now);
  l.run(50);
  CHECK(l.leds.state() == Leds::State::GRID);
  l.leds.set_meter(1031, l.now);
  l.run(50);
  CHECK(l.leds.state() == Leds::State::WATER);
  l.run(35000);
  CHECK(l.leds.state() == Leds::State::GRID);
  // Liters that ran while disconnected are not running now
  l.d.set_connected(false);
  l.run(1000);
  l.d.set_connected(true);
  sim::base(l.d, "Morning", "Evening");
  l.leds.set_meter(1040, l.now);
  l.run(50);
  CHECK(l.leds.state() == Leds::State::STEADY);
}

static void test_led_switch_and_screen() {
  Lamp l;
  l.d.cfg.screen_timeout_ms = 60000;
  l.d.set_display(true, l.now);
  l.run(61000);
  CHECK(!l.d.awake());
  CHECK(!l.dark());  // the screen is off and the LEDs stay lit
  l.leds.enabled = false;
  CHECK(l.dark());
  l.leds.flash(Flash::PRESS, l.now);
  CHECK(l.dark());  // off is off, flashes included
  l.leds.enabled = true;
  uint8_t r, g, b;
  l.leds.pixel(0, r, g, b);
  CHECK(r == g && g == b && r > 100);
  l.run(100);
  l.leds.pixel(0, r, g, b);
  CHECK(!(r == g && g == b));  // the flash is over
  l.leds.brightness = 0;
  CHECK(l.dark());
  l.leds.brightness = 0.4f;
  l.d.set_connected(false);
  l.run(2000);
  CHECK(l.leds.state() == Leds::State::OFF);
  CHECK(l.dark());
  // The clock of the device goes back to 0 every 49 days: nothing jumps
  Lamp w;
  w.d.r.heating = 1;
  w.d.r.origin = Origin::GRID;
  w.run(1000);
  w.now = 0xFFFFFFFFu - 2000;
  w.leds.tick(w.d, w.now);
  float before = w.leds.level(), jump = 0;
  for (int i = 0; i < 100; i++) {
    w.now += 50;
    w.leds.tick(w.d, w.now);
    jump = std::max(jump, std::fabs(w.leds.level() - before));
    before = w.leds.level();
  }
  CHECK(jump < 0.17f);
}

// Every change of state, at the pace of the device (a frame every 16 ms): the brightness
// never jumps, the switch darkens every state, and so it does with a flash on top.
static void test_led_changes() {
  Lamp l;
  l.leds.set_meter(1000, l.now);
  l.d.r.heater_power = 1530;
  l.d.r.cutoff = 65.6f;
  int water = 0;
  auto steady = [&] { l.d.r.heating = 0, l.d.r.origin = Origin::NONE, l.d.r.actuator = Actuator::OFF, l.d.r.actuator_power = 0; };
  auto grid = [&] { l.d.r.heating = 1, l.d.r.origin = Origin::GRID, l.d.r.actuator = Actuator::ON, l.d.r.actuator_power = 1530; };
  auto solar = [&] { l.d.r.heating = 1, l.d.r.origin = Origin::SOLAR, l.d.r.actuator = Actuator::AUTOMATIC, l.d.r.actuator_power = 400; };
  auto tap = [&] { l.leds.set_meter(1000 + ++water, l.now); };
  auto unknown = [&] { steady(), l.d.r.tank_temp = NA; };
  auto known = [&] { l.d.r.tank_temp = 50; };
  struct Step { std::function<void()> go; Leds::State state; uint32_t ms; };
  std::vector<Step> steps = {
      {steady, Leds::State::STEADY, 3000}, {grid, Leds::State::GRID, 2300},   {steady, Leds::State::STEADY, 3000},
      {solar, Leds::State::SOLAR, 3700},   {grid, Leds::State::GRID, 2450},   {solar, Leds::State::SOLAR, 1900},
      {tap, Leds::State::WATER, 5250},     {steady, Leds::State::WATER, 500}, {grid, Leds::State::WATER, 500},
      {[] {}, Leds::State::GRID, 31000},   {tap, Leds::State::WATER, 3000},   {steady, Leds::State::WATER, 500},
      {[] {}, Leds::State::STEADY, 33000}, {unknown, Leds::State::OFF, 3000}, {grid, Leds::State::GRID, 2800},
      {unknown, Leds::State::OFF, 3000},   {known, Leds::State::STEADY, 3000},
  };
  float jump = 0, before = l.leds.level();
  for (int pass = 0; pass < 2; pass++) {
    l.leds.enabled = pass == 0;
    for (const Step &s : steps) {
      s.go();
      for (uint32_t end = l.now + s.ms; l.now < end;) {
        l.now += 16;
        l.d.tick(l.now);
        l.leds.tick(l.d, l.now);
        jump = std::max(jump, std::fabs(l.leds.level() - before));
        before = l.leds.level();
        if (pass == 1) {
          if (l.now % 800 < 16) l.leds.flash(Flash::CONFIRM, l.now);
          CHECK(l.dark());
        }
      }
      CHECK(l.leds.state() == s.state);
    }
  }
  CHECK(jump < 0.11f);
  CHECK(jump > 0.04f);  // and it did blink
}

// led_off_delay: the LEDs turn off some time after the screen, and come back with it.
static void test_led_off_delay() {
  auto heat = [](Lamp &l) {
    l.d.r.heating = 1;
    l.d.r.origin = Origin::GRID;
    l.d.r.actuator = Actuator::ON;
  };
  // Lit at some moment of a stretch: a blink goes through zero, so one look is not enough
  auto lit = [](Lamp &l, uint32_t ms) {
    bool any = false;
    for (uint32_t end = l.now + ms; l.now < end;) {
      l.run(50);
      any = any || !l.dark();
    }
    return any;
  };

  // never (the default): the screen can be off for a day and nothing changes
  {
    Lamp l, same;
    l.d.cfg.screen_timeout_ms = same.d.cfg.screen_timeout_ms = 60000;
    same.d.cfg.screen_timeout_ms = 0;  // this one never turns its screen off
    l.d.set_display(true, l.now);
    for (int i = 0; i < 1728; i++) {
      l.run(50000);
      same.run(50000);
      uint8_t a[3], b[3];
      for (int p = 0; p < Leds::COUNT; p++) {
        l.leds.pixel(p, a[0], a[1], a[2]);
        same.leds.pixel(p, b[0], b[1], b[2]);
        CHECK(a[0] == b[0] && a[1] == b[1] && a[2] == b[2]);
      }
    }
    CHECK(!l.d.awake() && same.d.awake());
    CHECK(!l.dark());
    CHECK_EQ(l.leds.visible(), 1.0f);
  }

  // 3 min: lit at 2:59 after the screen went off, dark shortly after 3:00
  {
    Lamp l;
    l.leds.set_off_delay(180000);
    l.d.cfg.screen_timeout_ms = 60000;
    l.d.set_display(true, l.now);
    l.run(59000);
    CHECK(l.d.awake());
    l.run(1100);
    CHECK(!l.d.awake());
    l.run(178900);  // 2:59 after the screen went off
    CHECK(!l.dark());
    CHECK_EQ(l.leds.visible(), 1.0f);
    l.run(1100);  // 3:00: the fade has started and takes about 2 s
    CHECK(l.leds.visible() < 1.0f && l.leds.visible() > 0.0f);
    CHECK(!l.dark());
    float before = l.leds.visible(), step = 0;
    for (int i = 0; i < 40; i++) {
      l.run(50);
      step = std::max(step, before - l.leds.visible());
      before = l.leds.visible();
    }
    CHECK(step < 0.03f);  // a fade, not a jump
    l.run(500);
    CHECK(l.dark());
    CHECK_EQ(l.leds.visible(), 0.0f);
    // Also while heating and with water running: they stay off, and the state is still followed
    heat(l);
    CHECK(!lit(l, 5000));
    CHECK(l.leds.state() == Leds::State::GRID);
    l.leds.set_meter(1000, l.now);
    l.leds.set_meter(1001, l.now);
    CHECK(!lit(l, 3000));
    CHECK(l.leds.state() == Leds::State::WATER);
    l.leds.flash(Flash::PRESS, l.now);
    CHECK(l.dark());
    // They come back with the screen, in about half a second
    l.d.set_display(true, l.now);
    l.run(250);
    CHECK(l.leds.visible() > 0.0f && l.leds.visible() < 1.0f);
    l.run(400);
    CHECK_EQ(l.leds.visible(), 1.0f);
    CHECK(lit(l, 2000));
    // A gesture brings them back too
    l.d.set_display(false, l.now);
    l.run(183000);
    CHECK(l.dark());
    l.d.on_press(l.now);
    CHECK(lit(l, 2000));
    CHECK_EQ(l.leds.visible(), 1.0f);
    // The screen back on before the time is up starts the count again
    l.d.set_display(false, l.now);
    l.run(170000);
    l.d.set_display(true, l.now);
    l.run(1000);
    l.d.set_display(false, l.now);
    l.run(170000);
    CHECK_EQ(l.leds.visible(), 1.0f);
    l.run(13000);
    CHECK(l.dark());
  }

  // The switch wins both ways
  {
    Lamp l;
    l.leds.set_off_delay(180000);
    l.leds.enabled = false;
    CHECK(l.dark());  // off with the screen on
    l.d.set_display(false, l.now);
    l.run(60000);
    CHECK(l.dark());  // off before the time is up
    l.leds.enabled = true;
    CHECK(!l.dark());  // on: lit until the time is up
    l.run(123000);
    CHECK(l.dark());
    l.leds.enabled = false;
    l.leds.enabled = true;
    CHECK(l.dark());  // turning the switch on does not bring them back: the screen does
    l.d.set_display(true, l.now);
    l.leds.enabled = false;
    l.run(2000);
    CHECK(l.dark());  // and with the switch off the screen does not either
    l.leds.enabled = true;
    CHECK(!l.dark());
  }

  // 0s: they go with the screen, with nothing in between but the fade
  {
    Lamp l;
    l.leds.set_off_delay(0);
    l.d.cfg.screen_timeout_ms = 0;
    l.run(600000);  // at start-up the screen counts as just turned on: nothing to wait for
    CHECK_EQ(l.leds.visible(), 1.0f);
    CHECK(!l.dark());
    l.d.cfg.screen_timeout_ms = 60000;
    l.d.set_display(true, l.now);
    l.run(59900);
    CHECK_EQ(l.leds.visible(), 1.0f);
    l.run(2700);
    CHECK(l.dark());
  }

  // screen_timeout 0s: the screen never turns off by itself, and neither do the LEDs
  {
    Lamp l;
    l.leds.set_off_delay(0);
    l.d.cfg.screen_timeout_ms = 0;
    l.d.set_display(true, l.now);
    l.run(86400000);
    CHECK(l.d.awake());
    CHECK_EQ(l.leds.visible(), 1.0f);
    CHECK(!l.dark());
  }

  // The 32-bit clock goes round while they wait, and while they are off
  {
    Lamp l;
    // Lamp::run() stops at the end of the clock: this one goes through it
    auto pass = [&l](uint32_t ms) {
      for (uint32_t i = 0; i < ms / 50; i++) {
        l.now += 50;
        l.d.tick(l.now);
        l.leds.tick(l.d, l.now);
      }
    };
    l.leds.set_off_delay(180000);
    l.now = 0xFFFFFFFFu - 100000;  // the screen goes off 100 s before the clock goes round
    l.d.tick(l.now);
    l.leds.tick(l.d, l.now);
    l.d.set_display(false, l.now);
    pass(179000);
    CHECK(l.now < 100000u);  // the clock went round
    CHECK_EQ(l.leds.visible(), 1.0f);
    CHECK(!l.dark());
    pass(3600);
    CHECK(l.dark());
    // 49.7 days later the clock passes the moment the screen went off: still off
    l.now = 0xFFFFFFFFu - 100000 - 5000;
    for (int i = 0; i < 400; i++) {
      l.now += 50;
      l.d.tick(l.now);
      l.leds.tick(l.d, l.now);
      CHECK(l.dark());
    }
    l.d.set_display(true, l.now);
    l.run(1000);
    CHECK(!l.dark());
  }
}

// night_start equal to night_end = no night, at any hour and whatever the hour is.
static void test_no_night() {
  for (int same : {0, 7 * 60, 22 * 60, 23 * 60 + 59}) {
    uint32_t now;
    Dial d = ready(now);
    d.cfg.screen_timeout_ms = 0;
    d.cfg.night_start_min = d.cfg.night_end_min = same;
    for (int quarter = 0; quarter < 96; quarter++) {
      d.set_time(true, sim::at(quarter / 4.0f), sim::UTC_OFFSET);
      d.tick(now);
      CHECK(!d.is_night());
      CHECK(d.view() != View::NIGHT);
      CHECK(d.frame().backlight == Backlight::DAY);
    }
  }
  // The same dial with different hours does have a night
  uint32_t now;
  Dial d = ready(now);
  d.cfg.screen_timeout_ms = 0;
  d.cfg.night_start_min = 22 * 60;
  d.cfg.night_end_min = 7 * 60;
  d.set_time(true, sim::at(23), sim::UTC_OFFSET);
  d.tick(now);
  CHECK_EQ(d.view(), View::NIGHT);
}

int main() {
  test_calculations();
  test_boot();
  test_boost();
  test_cancel_countdown();
  test_not_confirmed();
  test_offline();
  test_knob_only_features_off();
  test_edit_conflict();
  test_display_failed();
  test_appointment_arrives_late();
  test_navigation();
  test_shadow_and_off();
  test_limits();
  test_priorities();
  test_unknown_values();
  test_screen();
  test_all_screens();
  test_renderer();
  test_led_states();
  test_led_temperature();
  test_led_water();
  test_led_switch_and_screen();
  test_led_changes();
  test_led_off_delay();
  test_no_night();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
