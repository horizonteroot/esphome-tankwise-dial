"""Checks on the configuration files that need no compiler.

Run with: pytest tests/test_config.py   (needs PyYAML and Jinja2)
"""

from __future__ import annotations

from pathlib import Path

import jinja2
import pytest
import yaml

ROOT = Path(__file__).resolve().parent.parent
MAIN = ROOT / "tankwise-dial.yaml"
PACKAGES = sorted((ROOT / "packages").rglob("*.yaml"))
CODE = "dial"


class _Loader(yaml.SafeLoader):
    """Reads the ESPHome files without resolving !include, !secret or !lambda."""


_Loader.add_multi_constructor("!", lambda loader, suffix, node: None)


def load(path: Path):
    return yaml.load(path.read_text(encoding="utf-8"), Loader=_Loader)


def template_switches() -> list[tuple[str, dict]]:
    found = []
    for path in PACKAGES:
        for switch in (load(path) or {}).get("switch") or []:
            if switch.get("platform") == "template":
                found.append((f"{path.relative_to(ROOT)}: {switch.get('id')}", switch))
    return found


def test_every_template_switch_says_its_restore_mode():
    """Without restore_mode a template switch is ALWAYS_OFF: ESPHome runs its turn_off_action
    during start-up. For the Display switch that turned the screen off before the logo."""
    switches = template_switches()
    assert any(name.endswith("display_switch") for name, _ in switches)
    missing = [name for name, switch in switches if "restore_mode" not in switch]
    assert not missing, f"template switches without restore_mode: {missing}"


def test_the_display_switch_restores_nothing():
    display = next(switch for name, switch in template_switches() if name.endswith("display_switch"))
    assert display["restore_mode"] == "DISABLED"


def test_the_touch_screen_is_set_up_after_the_display():
    """The display turns on the supply of the touch controller at priority 600."""
    hardware = load(ROOT / "packages" / "hardware.yaml")
    assert "setup_priority" not in hardware["display"][0]
    bus, touch = hardware["i2c"][0], hardware["touchscreen"][0]
    assert touch["i2c_id"] == bus["id"]
    assert 600 > bus["setup_priority"] > touch["setup_priority"]
    assert touch["skip_probe"] is True


def test_the_new_options_change_nothing_by_default():
    for path in (MAIN, ROOT / "dev" / "preview.yaml"):
        substitutions = load(path)["substitutions"]
        assert substitutions["display_rotation"] == "0", path.name
        assert substitutions["led_off_delay"] == "never", path.name
    assert load(ROOT / "packages" / "ui.yaml")["lvgl"]["rotation"] == "${display_rotation}"


@pytest.mark.parametrize(
    ("value", "ms"),
    [("never", -1), ("0s", 0), ("500ms", 500), ("30s", 30000), ("3min", 180000), ("1h", 3600000)],
)
def test_led_off_delay_is_read_as_milliseconds(value, ms):
    expression = load(ROOT / "packages" / "ui.yaml")["substitutions"]["led_off_delay_ms"]
    assert expression.startswith("${") and expression.endswith("}")
    rendered = jinja2.Environment().from_string("{{" + expression[2:-1] + "}}").render(led_off_delay=value)
    assert int(rendered) == ms


def test_versions_agree():
    main = MAIN.read_text(encoding="utf-8")
    version = load(MAIN)["esphome"]["project"]["version"]
    assert f"TankWise Dial {version}:" in main.splitlines()[1]
    assert (ROOT / "CHANGELOG.md").read_text(encoding="utf-8").split("\n## ")[1].startswith(version)


def test_no_action_of_the_old_domain_is_left():
    """TankWise 0.34.0 renamed its domain: tankwise.boost is now tankwise_heater.boost. The
    entities kept their names, so only the actions are looked at, in every file of the firmware."""
    actions = []
    for path in [MAIN, *PACKAGES]:
        for line in path.read_text(encoding="utf-8").splitlines():
            if line.strip().startswith("action:"):
                actions.append((path.name, line.split(":", 1)[1].strip()))
    tankwise = sorted(action for _, action in actions if "tankwise" in action)
    assert tankwise == ["tankwise_heater.boost", "tankwise_heater.cancel_boost", "tankwise_heater.get_plan"]
    assert not [found for found in actions if found[1].startswith("tankwise.")]
    for path in [ROOT / "README.md", *sorted((ROOT / "docs").glob("*.md")), *sorted((ROOT / CODE).glob("*.h"))]:
        text = path.read_text(encoding="utf-8")
        for name in ("boost", "cancel_boost", "get_plan"):
            assert f"tankwise.{name}" not in text, path.name
