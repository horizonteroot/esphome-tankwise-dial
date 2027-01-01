// TankWise Dial and TankWise Knob: reads the plan out of the answer of Home Assistant.
//
// packages/tankwise.yaml asks for the plan with an action and a response template. Home
// Assistant does not send back what the template gives as it is: it wraps it,
//
//   {"response": {"n": ..., "h": [...], "b": [...], "s": [...], "r": [...]}}
//
// so everything is read from inside "response". Only this file needs ArduinoJson; it is
// tested with the real library in tests/test_plan.py.
#pragma once

#if __has_include("esphome/components/json/json_util.h")
#include "esphome/components/json/json_util.h"
#else
#include <ArduinoJson.h>
#endif

#include <string>

#include "twd_core.h"

namespace twd {

// A number, or NaN when it is missing or null. ArduinoJson's as<float>() turns a null into
// 0, which would be shown as a real cost or temperature.
inline float plan_number(JsonVariantConst v) { return v.is<float>() ? v.as<float>() : NA; }

// Fills `plan` from the answer to tankwise_heater.get_plan. Returns false, and leaves `plan` as it
// was, when the answer is not the wrapped object described above.
inline bool read_plan(Plan &plan, JsonObjectConst answer) {
  JsonObjectConst data = answer["response"].as<JsonObjectConst>();
  if (data.isNull()) return false;
  Plan p;
  p.next_heating = data["n"].as<long long>();
  for (JsonArrayConst h : data["h"].as<JsonArrayConst>())
    p.heatings.push_back({h[0].as<long long>(), h[1].as<long long>(), plan_number(h[2]), plan_number(h[3]),
                          h[4].as<int>() != 0});
  for (JsonArrayConst b : data["b"].as<JsonArrayConst>())
    p.blocks.push_back({b[0] | std::string(), b[1].as<long long>(), plan_number(b[2]), plan_number(b[3]),
                        b[4].as<int>() != 0});
  for (JsonArrayConst s : data["s"].as<JsonArrayConst>())
    p.surplus.push_back({s[0].as<long long>(), plan_number(s[1])});
  JsonArrayConst r = data["r"].as<JsonArrayConst>();
  if (r.size() == 2) {
    float liters = plan_number(r[0]);
    p.risk = true;
    p.risk_liters = ok(liters) && liters >= 0 ? liters : NA;  // -1 = not known
    p.risk_start = r[1].as<long long>();
  }
  p.valid = true;
  plan = p;
  return true;
}

}  // namespace twd
