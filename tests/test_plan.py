"""The plan, from the template that runs in Home Assistant to what the firmware reads.

The response template of packages/tankwise.yaml is rendered here with Jinja, wrapped the way
Home Assistant wraps it, and read by dial/twd_plan.h built with the real ArduinoJson
(tests/test_plan.cpp).

Run with: pytest tests/test_plan.py   (needs PyYAML, Jinja2, a C++17 compiler and ArduinoJson)

ArduinoJson is looked for in $ARDUINOJSON_DIR, in tests/.deps/ and in the ESPHome build
folders of a firmware compiled before. The workflow downloads it into tests/.deps/. Without
it the tests are skipped on a computer and fail in the workflow.
"""

from __future__ import annotations

import ast
import json
import os
import shutil
import subprocess
from datetime import datetime
from pathlib import Path

import jinja2
import pytest
import yaml

ROOT = Path(__file__).resolve().parent.parent
CODE = ROOT / "dial"


class _Loader(yaml.SafeLoader):
    """Reads the ESPHome files without resolving !include, !secret or !lambda."""


_Loader.add_multi_constructor("!", lambda loader, suffix, node: loader.construct_scalar(node))


def fetch_plan_action() -> dict:
    package = yaml.load((ROOT / "packages" / "tankwise.yaml").read_text(encoding="utf-8"), Loader=_Loader)
    script = next(s for s in package["script"] if s["id"] == "fetch_plan")
    return script["then"][0]["if"]["then"][0]["homeassistant.action"]


TEMPLATE = fetch_plan_action()["response_template"]

# What sensor.tankwise_plan looks like, with times as TankWise writes them.
PLAN = {
    "heatings": [
        {"start": "2026-12-02T03:00:00+01:00", "end": "2026-12-02T04:00:00+01:00", "kwh": 1.475, "cost": 0.2},
        {
            "start": "2026-12-02T21:00:00+01:00",
            "end": "2026-12-02T22:00:00+01:00",
            "kwh": 1.475,
            "cost": 0.29,
            "rescue": True,
        },
    ],
    "blocks": [
        {"name": "Morning", "start": "2026-12-02T06:30:00+01:00", "liters": 55, "predicted_temperature": 48.2},
        {
            "name": 'Kids\' "bath" ñ',
            "start": "2026-12-02T19:00:00+01:00",
            "liters": 143,
            "predicted_temperature": 58,
            "at_risk": True,
        },
    ],
    "expected_surplus": {"2026-12-02T12:00:00+01:00": 0.904, "2026-12-02T13:00:00+01:00": 1.476},
    "risks": [{"missing_liters": 12, "start": "2026-12-02T19:00:00+01:00"}],
}
NEXT_HEATING = "2026-12-02T03:00:00+01:00"


def ts(text: str) -> int:
    return int(datetime.fromisoformat(text).timestamp())


def render(plan: dict | None, next_heating: str = NEXT_HEATING, template: str = TEMPLATE) -> str:
    """The template as Home Assistant renders it, with the three functions it uses."""

    def as_timestamp(value, default=None):
        try:
            return datetime.fromisoformat(value).timestamp()
        except (TypeError, ValueError):
            if default is None:
                raise
            return default

    env = jinja2.Environment()
    env.globals.update(
        state_attr=lambda entity, name: (plan or {}).get(name) if entity == "sensor.tankwise_plan" else None,
        states=lambda entity: next_heating if entity == "sensor.tankwise_next_heating" else "unknown",
        as_timestamp=as_timestamp,
    )
    return env.from_string(template.replace("${tw}", "tankwise")).render()


def answer(rendered: str) -> str:
    """What reaches the device: Home Assistant turns the text of the template into an object
    when it can (literal_eval, as its templates do) and sends {"response": <that>}."""
    try:
        result = ast.literal_eval(rendered)
    except (ValueError, SyntaxError):
        result = rendered
    if isinstance(result, str):
        result = rendered
    return json.dumps({"response": result})


def arduinojson() -> Path | None:
    places = []
    if os.environ.get("ARDUINOJSON_DIR"):
        places.append(Path(os.environ["ARDUINOJSON_DIR"]))
    places.append(ROOT / "tests" / ".deps")
    places += sorted(ROOT.glob(".esphome/build/*/managed_components/bblanchon__arduinojson/src"))
    places += sorted(ROOT.glob(".esphome/build/*/.piolibdeps/*/ArduinoJson/src"))
    return next((p for p in places if (p / "ArduinoJson.h").is_file()), None)


@pytest.fixture(scope="session")
def reader(tmp_path_factory):
    compiler = shutil.which("c++") or shutil.which("g++")
    library = arduinojson()
    if not compiler or not library:
        if os.environ.get("CI"):
            pytest.fail("the workflow must have a C++ compiler and ArduinoJson in tests/.deps/")
        pytest.skip("no C++ compiler or no ArduinoJson")
    binary = tmp_path_factory.mktemp("plan") / "test_plan"
    subprocess.run(
        [compiler, "-std=c++17", "-Wall", "-Wextra", "-I", str(CODE), "-I", str(library), "-o", str(binary)]
        + [str(ROOT / "tests" / "test_plan.cpp")],
        check=True,
    )

    def read(text: str) -> dict[str, list[list[str]]]:
        out = subprocess.run([str(binary)], input=text, check=True, capture_output=True, text=True, encoding="utf-8")
        rows: dict[str, list[list[str]]] = {}
        for line in out.stdout.splitlines():
            kind, *values = line.split("|")
            rows.setdefault(kind, []).append(values)
        return rows

    return read


def unchanged(rows) -> bool:
    """The plan from the time before is still there, whole."""
    return (
        rows["valid"] == [["1"]]
        and rows["next"] == [["111"]]
        and rows["heating"] == [["111", "222", "1.500", "9.500", "0"]]
        and "block" not in rows
    )


def test_the_template_does_not_end_in_tojson():
    assert "tojson" not in TEMPLATE


def test_the_action_asks_for_the_response():
    action = fetch_plan_action()
    assert action["action"] == "tankwise_heater.get_plan"
    assert action["capture_response"] is True
    assert "twd::read_plan(twd::dial().plan, response)" in action["on_success"][0]["lambda"]


def test_the_wrapped_answer_is_read_whole(reader):
    sent = answer(render(PLAN))
    assert set(json.loads(sent)) == {"response"}
    assert isinstance(json.loads(sent)["response"], dict)
    rows = reader(sent)
    assert rows["read"] == [["1"]] and rows["valid"] == [["1"]]
    assert rows["next"] == [[str(ts(NEXT_HEATING))]]
    assert rows["heating"] == [
        [str(ts("2026-12-02T03:00:00+01:00")), str(ts("2026-12-02T04:00:00+01:00")), "1.475", "0.200", "0"],
        [str(ts("2026-12-02T21:00:00+01:00")), str(ts("2026-12-02T22:00:00+01:00")), "1.475", "0.290", "1"],
    ]
    assert rows["block"] == [
        ["Morning", str(ts("2026-12-02T06:30:00+01:00")), "55.0", "48.2", "0"],
        ['Kids\' "bath" ñ', str(ts("2026-12-02T19:00:00+01:00")), "143.0", "58.0", "1"],
    ]
    assert rows["surplus"] == [
        [str(ts("2026-12-02T12:00:00+01:00")), "0.904"],
        [str(ts("2026-12-02T13:00:00+01:00")), "1.476"],
    ]
    assert rows["risk"] == [["12.0", str(ts("2026-12-02T19:00:00+01:00"))]]
    assert rows["screen"] == [["1", "0.20 €"]]


def test_an_empty_plan_is_a_plan(reader):
    rows = reader(answer(render(None, next_heating="unknown")))
    assert rows["read"] == [["1"]] and rows["valid"] == [["1"]]
    assert rows["next"] == [["0"]]
    assert not {"heating", "block", "surplus", "risk"} & set(rows)


def test_a_null_is_not_a_zero(reader):
    plan = json.loads(json.dumps(PLAN))
    plan["heatings"][0]["cost"] = None
    plan["heatings"][0]["kwh"] = None
    plan["blocks"][0]["predicted_temperature"] = None
    plan["blocks"][0]["liters"] = None
    plan["expected_surplus"]["2026-12-02T12:00:00+01:00"] = None
    plan["risks"][0]["missing_liters"] = None
    sent = answer(render(plan))
    # It still travels as an object, with JSON nulls in it
    data = json.loads(sent)["response"]
    assert isinstance(data, dict)
    assert data["h"][0][2] is None and data["h"][0][3] is None
    rows = reader(sent)
    assert rows["read"] == [["1"]]
    assert rows["heating"][0][2:4] == ["nan", "nan"]
    assert rows["heating"][1][2:4] == ["1.475", "0.290"]
    assert rows["block"][0][2:4] == ["nan", "nan"]
    assert rows["surplus"][0][1] == "nan" and rows["surplus"][1][1] == "1.476"
    assert rows["risk"][0][0] == "nan"
    assert rows["screen"] == [["1", "-- €"]]


@pytest.mark.parametrize(
    "sent",
    [
        # What the firmware read before: the plan at the top, with no "response" around it
        json.dumps({"n": 1796180400, "h": [[1796180400, 1796184000, 1.475, 0.2, 0]], "b": [], "s": [], "r": []}),
        json.dumps({}),
        json.dumps({"response": None}),
        json.dumps({"response": []}),
        json.dumps({"response": 0}),
        json.dumps({"response": "{'n': 0, 'h': [], 'b': [], 's': [], 'r': []}"}),
    ],
)
def test_an_unexpected_answer_keeps_the_plan(reader, sent):
    rows = reader(sent)
    assert rows["read"] == [["0"]]
    assert unchanged(rows)


def test_with_tojson_a_null_turned_the_plan_into_a_text(reader):
    """Why "| tojson" was removed: "null" is not something literal_eval reads, so Home
    Assistant sent the whole plan as one string. Now that is refused, not shown as empty."""
    plan = json.loads(json.dumps(PLAN))
    plan["heatings"][0]["cost"] = None
    old = TEMPLATE.replace("'r': ns.r} }}", "'r': ns.r} | tojson }}")
    assert old != TEMPLATE
    sent = answer(render(plan, template=old))
    assert isinstance(json.loads(sent)["response"], str)
    rows = reader(sent)
    assert rows["read"] == [["0"]]
    assert unchanged(rows)
