// Reads an answer of Home Assistant (JSON, on standard input) with twd_plan.h and the real
// ArduinoJson, over a plan that was already there, and prints what the plan is afterwards.
// Built and checked by tests/test_plan.py.
#include <cstdio>
#include <iostream>
#include <iterator>
#include <string>

#include "twd_plan.h"

using namespace twd;

int main() {
  std::string text((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
  JsonDocument doc;
  if (deserializeJson(doc, text)) {
    printf("not json\n");
    return 2;
  }
  // The plan from the time before: one heating at 111 that cost 9.5
  Plan plan;
  plan.valid = true;
  plan.next_heating = 111;
  plan.heatings.push_back({111, 222, 1.5f, 9.5f, false});

  bool read = read_plan(plan, doc.as<JsonObjectConst>());
  printf("read|%d\n", read ? 1 : 0);
  printf("valid|%d\n", plan.valid ? 1 : 0);
  printf("next|%lld\n", (long long) plan.next_heating);
  for (const auto &h : plan.heatings)
    printf("heating|%lld|%lld|%.3f|%.3f|%d\n", (long long) h.start, (long long) h.end, h.kwh, h.cost, h.rescue ? 1 : 0);
  for (const auto &b : plan.blocks)
    printf("block|%s|%lld|%.1f|%.1f|%d\n", b.name.c_str(), (long long) b.start, b.liters, b.predicted, b.at_risk ? 1 : 0);
  for (const auto &s : plan.surplus) printf("surplus|%lld|%.3f\n", (long long) s.hour, s.kwh);
  if (plan.risk) printf("risk|%.1f|%lld\n", plan.risk_liters, (long long) plan.risk_start);

  // What the Plan screen says about the first heating: an unknown cost is "--", never "0.00"
  Dial d;
  d.cfg.screen_timeout_ms = 0;
  d.cfg.night_start_min = d.cfg.night_end_min = 0;
  d.r.liters = 56;
  d.plan = plan;
  if (plan.valid && !plan.heatings.empty()) {
    d.set_time(true, plan.heatings[0].start - 3600, 0);
    d.set_connected(true);
    uint32_t now = 1000;
    d.tick(now);
    now += d.cfg.boot_min_ms + 10;
    d.tick(now);
    d.on_press(now);
    d.tick(now);
    printf("screen|%d|%s\n", d.view() == View::PLAN ? 1 : 0, d.frame().foot.c_str());
  }
  return 0;
}
