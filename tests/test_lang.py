"""Checks on the language files and on how their texts fit the round screen.

Run with: pytest tests/test_lang.py   (needs PyYAML, Pillow and a C++17 compiler)
"""

from __future__ import annotations

import math
import re
import shutil
import subprocess
from pathlib import Path

import pytest
import yaml
from PIL import ImageFont

ROOT = Path(__file__).resolve().parent.parent
LANGUAGES = sorted(p.stem for p in (ROOT / "lang").glob("*.yaml"))
CONFIG_FILES = [ROOT / "tankwise-dial.yaml", *sorted((ROOT / "packages").rglob("*.yaml"))]

# Radius, in pixels, of the part of the 240 px glass that is free for text (the ring of
# the screens is drawn outside it).
SAFE_RADIUS = 106
# Appointment names used for the measurements: about as long as one fits.
APPOINTMENTS = {"en": ("Morning", "Evening"), "es": ("Mañana", "Noche")}


class _Loader(yaml.SafeLoader):
    """Reads the ESPHome files without resolving !include, !secret or !lambda."""


_Loader.add_multi_constructor("!", lambda loader, suffix, node: None)


def load(path: Path):
    return yaml.load(path.read_text(encoding="utf-8"), Loader=_Loader)


def texts(language: str) -> dict[str, str]:
    return load(ROOT / "lang" / f"{language}.yaml")["substitutions"]


UI = load(ROOT / "packages" / "ui.yaml")
FONTS = {f["id"]: f for f in UI["font"]}


def font(font_id: str) -> ImageFont.FreeTypeFont:
    spec = FONTS[font_id]
    name = Path(spec["file"]).name
    return ImageFont.truetype(str(ROOT / "fonts" / name), spec["size"])


def width(font_id: str, text: str, letter_space: int = 0) -> float:
    return font(font_id).getlength(text) + letter_space * len(text)


def height(font_id: str) -> int:
    ascent, descent = font(font_id).getmetrics()
    return ascent + descent


def chord(y_top: float, y_bottom: float) -> float:
    """Width of the free circle across a band given from the centre of the screen."""
    reach = max(abs(y_top), abs(y_bottom))
    assert reach < SAFE_RADIUS, "the band is outside the screen"
    return 2 * math.sqrt(SAFE_RADIUS**2 - reach**2)


def labels(widget) -> dict[str, dict]:
    """Every label of the LVGL tree that has an id, by id."""
    found = {}
    if isinstance(widget, dict):
        for kind, body in widget.items():
            if kind == "label" and isinstance(body, dict) and "id" in body:
                found[body["id"]] = body
            found.update(labels(body))
    elif isinstance(widget, list):
        for item in widget:
            found.update(labels(item))
    return found


LABELS = labels(UI["lvgl"]["widgets"])


def test_there_are_two_languages():
    assert LANGUAGES == ["en", "es"]


def test_same_keys_in_every_language():
    reference = texts("en")
    for language in LANGUAGES:
        assert list(texts(language)) == list(reference), f"lang/{language}.yaml differs from en"


def test_same_placeholders_in_every_language():
    reference = texts("en")
    for language in LANGUAGES:
        for key, value in texts(language).items():
            assert value.strip(), f"{language}: {key} is empty"
            assert value.count("%s") == reference[key].count("%s"), f"{language}: {key}"
            assert value.count("%s") == (1 if key.endswith("_fmt") else 0), f"{language}: {key}"
            assert '"' not in value and "\\" not in value, f"{language}: {key}"


def test_every_key_is_used_and_defined():
    used = set()
    for path in CONFIG_FILES:
        used.update(re.findall(r"\$\{\s*((?:t|name)_\w+|decimal_separator)\s*\}", path.read_text(encoding="utf-8")))
    for language in LANGUAGES:
        assert used == set(texts(language)), f"lang/{language}.yaml"


def test_fonts_have_every_character():
    glyphs = set("".join(FONTS["font_top"]["glyphs"]))
    for font_id, spec in FONTS.items():
        have = set("".join(spec["glyphs"]) if isinstance(spec["glyphs"], list) else spec["glyphs"])
        ttf = font(font_id)
        for ch in have:
            assert ttf.getmask(ch).getbbox() or ch == " ", f"{font_id} has no '{ch}'"
    for language in LANGUAGES:
        for key, value in texts(language).items():
            if key.startswith("t_"):
                missing = set(value.replace("%s", "")) - glyphs
                assert not missing, f"{language}: {key} uses {missing}"
        for name in APPOINTMENTS[language]:
            assert not set(name) - glyphs


def test_labels_are_inside_the_circle():
    """The box of every text line, as wide as it can get, fits the free circle."""
    for label_id in ("w_top", "w_sub", "w_foot"):
        label = LABELS[label_id]
        assert label["long_mode"] == "DOT", label_id  # too long: dots, never over the ring
        h = height(label["text_font"])
        assert label["width"] <= chord(label["y"] - h / 2, label["y"] + h / 2), label_id


def dump(language: str, tmp_path: Path) -> list[tuple[str, int, str]]:
    """Builds tests/dump_texts.cpp for a language and returns what it prints."""
    compiler = shutil.which("c++") or shutil.which("g++")
    if not compiler:
        pytest.skip("no C++ compiler")
    strings = texts(language)
    ui_text = (ROOT / "packages" / "ui.yaml").read_text(encoding="utf-8")
    assignments = re.findall(r"s\.(\w+(?:\[\d\])?) = \"\$\{(t_\w+)\}\";", ui_text)
    assert len(assignments) == sum(k.startswith("t_") for k in strings)
    lines = ["// Generated by tests/test_lang.py", "inline void apply_language(twd::Config &c) {"]
    lines.append(f"  c.decimal = '{strings['decimal_separator']}';")
    lines.append('  c.currency = "€";')
    lines.append(f'  c.appointment_name = "{APPOINTMENTS[language][0]}";')
    lines += [f'  c.s.{field} = "{strings[key]}";' for field, key in assignments]
    lines.append("}")
    lines.append(f'static const char *const APPOINTMENT_1 = "{APPOINTMENTS[language][0]}";')
    lines.append(f'static const char *const APPOINTMENT_2 = "{APPOINTMENTS[language][1]}";')
    (tmp_path / "lang_strings.h").write_text("\n".join(lines) + "\n", encoding="utf-8")
    binary = tmp_path / "dump_texts"
    subprocess.run(
        [compiler, "-std=c++17", "-I", str(tmp_path), "-o", str(binary), str(ROOT / "tests" / "dump_texts.cpp")],
        check=True,
    )
    out = subprocess.run([str(binary)], check=True, capture_output=True, text=True, encoding="utf-8").stdout
    rows = []
    for row in out.splitlines():
        slot, size, text = row.split("|", 2)
        rows.append((slot, int(size), text))
    return rows


@pytest.mark.parametrize("language", LANGUAGES)
def test_no_text_overflows(language, tmp_path):
    rows = dump(language, tmp_path)
    assert len(rows) > 150
    hero_row = UI["lvgl"]["widgets"][1]["obj"]["widgets"][1]["obj"]
    gap = hero_row["layout"]["pad_column"]
    hero_y = hero_row["y"]
    problems = []
    for slot, size, text in rows:
        if slot in ("top", "sub", "foot"):
            label = LABELS[f"w_{slot}"]
            w, limit = width(label["text_font"], text), label["width"]
        elif slot == "hero":
            number, unit = text.split("|")
            font_id = f"font_hero{size}"
            w = width(font_id, number, -2 if size >= 92 else -1)
            if unit:
                w += gap + width("font_unit", unit)
            h = height(font_id) * 0.72  # digits and capitals: no descender, little above
            limit = chord(hero_y - h / 2, hero_y + h / 2)
            # A hero made of words has to be in a font that has letters
            assert not set(number) - set("".join(FONTS[font_id]["glyphs"])), f"{font_id}: {number}"
        elif slot == "status":
            label = LABELS["w_status"]
            h = height(label["text_font"])
            w, limit = width(label["text_font"], text), chord(label["y"] - h / 2, label["y"] + h / 2)
        else:  # the three probe readings
            label = LABELS["w_probe_outlet" if slot == "probe50" else "w_probe_bottom"]
            w, limit = width(label["text_font"], text), 2 * abs(LABELS["w_probe_bottom"]["x"])
        if w > limit:
            problems.append(f"{slot}: '{text}' is {w:.0f} px wide, {limit:.0f} px fit")
    assert not problems, "\n".join(problems)


@pytest.mark.parametrize("language", LANGUAGES)
def test_fixed_labels_fit(language):
    strings = texts(language)
    column = 2 * abs(LABELS["w_probe_bottom"]["x"])
    for key in ("t_outlet", "t_bottom", "t_inlet"):
        assert width("font_caption", strings[key]) <= column - 6, f"{language}: {key}"
