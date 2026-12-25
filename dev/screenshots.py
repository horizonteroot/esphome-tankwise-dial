#!/usr/bin/env python3
"""Draw the 14 screens in the desktop preview and turn them into the images of the README.

    python dev/screenshots.py en docs/images

It runs the preview tour itself (esphome -s language <language> -s tour true -s headless true
run dev/preview.yaml), which saves dev/.esphome/snapshots/tankwise-dial-preview/
<language>-NN-<screen>.bmp, and writes one round PNG per screen plus a sheet with the 14 of
them. The tour never overwrites a picture that is already there, so the pictures of that
language are deleted first: an image from an earlier run is never used. If any of the 14 is
missing afterwards, nothing is written. Needs ESPHome, SDL2 and Pillow.
"""

import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SNAPSHOTS = ROOT / "dev" / ".esphome" / "snapshots" / "tankwise-dial-preview"
FONT = ROOT / "fonts" / "BarlowSemiCondensed-SemiBold.ttf"
SCREENS = [
    ("boot", "Start-up"),
    ("home", "Rest"),
    ("target", "Turn"),
    ("count", "Release"),
    ("heat", "Heating"),
    ("sun", "Solar"),
    ("shower", "Shower"),
    ("plan", "Plan"),
    ("appointment", "Appointment"),
    ("probes", "Probes"),
    ("mode", "Mode"),
    ("alert", "Warning"),
    ("offline", "Offline"),
    ("night", "Night"),
]
SCALE = 2  # the screen is 240 px wide: doubled so it is not tiny on a web page
BACKGROUND = (18, 21, 27)


def round_screen(path: Path) -> Image.Image:
    """The picture as the round glass shows it, with a thin bezel, on a transparent square."""
    shot = Image.open(path).convert("RGB")
    size = shot.width * SCALE
    shot = shot.resize((size, size), Image.LANCZOS)
    pad = 16 * SCALE
    full = size + 2 * pad
    out = Image.new("RGBA", (full * 4, full * 4), (0, 0, 0, 0))
    draw = ImageDraw.Draw(out)
    draw.ellipse((0, 0, full * 4 - 1, full * 4 - 1), fill=(93, 99, 107, 255))
    edge = 2 * SCALE * 4
    draw.ellipse((edge, edge, full * 4 - 1 - edge, full * 4 - 1 - edge), fill=(174, 179, 185, 255))
    edge = 7 * SCALE * 4
    draw.ellipse((edge, edge, full * 4 - 1 - edge, full * 4 - 1 - edge), fill=(0, 0, 0, 255))
    out = out.resize((full, full), Image.LANCZOS)
    mask = Image.new("L", (size * 4, size * 4), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, size * 4 - 1, size * 4 - 1), fill=255)
    out.paste(shot, (pad, pad), mask.resize((size, size), Image.LANCZOS))
    return out


def expected(language: str) -> list[Path]:
    """The 14 pictures the tour saves for one language."""
    return [SNAPSHOTS / f"{language}-{index:02d}-{name}.bmp" for index, (name, _) in enumerate(SCREENS)]


def run_tour(language: str) -> str | None:
    """Deletes this language's pictures and draws them again. Returns what went wrong, if anything."""
    for old in SNAPSHOTS.glob(f"{language}-[0-9][0-9]-*.bmp"):
        old.unlink()
    esphome = shutil.which("esphome") or str(Path(sys.executable).with_name("esphome"))
    if not Path(esphome).exists():
        return "esphome was not found: install it, or activate the environment that has it"
    tour = f"-s language {language} -s tour true -s headless true run dev/preview.yaml"
    environment = dict(os.environ)
    environment.setdefault("SDL_VIDEODRIVER", "dummy")
    started = time.time()
    command = [esphome, *tour.split()]
    done = subprocess.run(command, check=False, cwd=ROOT, env=environment, capture_output=True, text=True)
    missing = [path.name for path in expected(language) if not path.exists() or path.stat().st_mtime < started - 2]
    if done.returncode != 0 or missing:
        sys.stderr.write((done.stdout + done.stderr)[-3000:])
        if missing:
            return f"the preview tour did not save {len(missing)} of the {len(SCREENS)} screens: {', '.join(missing)}"
        return f"the preview tour ended with status {done.returncode}"
    return None


def main() -> int:
    language = sys.argv[1] if len(sys.argv) > 1 else "en"
    target = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "docs" / "images"
    problem = run_tour(language)
    if problem:
        print(f"No image was written: {problem}", file=sys.stderr)
        return 1
    target.mkdir(parents=True, exist_ok=True)
    screens = []
    for (name, title), path in zip(SCREENS, expected(language)):
        picture = round_screen(path)
        picture.save(target / f"{name}.png")
        screens.append((picture, title))
    cell = screens[0][0].width
    gap, label, columns = 24 * SCALE, 34 * SCALE, 5
    rows = (len(screens) + columns - 1) // columns
    sheet = Image.new("RGB", (gap + columns * (cell + gap), gap + rows * (cell + label + gap)), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype(str(FONT), 22 * SCALE)
    for index, (picture, title) in enumerate(screens):
        x = gap + (index % columns) * (cell + gap)
        y = gap + (index // columns) * (cell + label + gap)
        sheet.paste(picture, (x, y), picture)
        draw.text((x + cell / 2, y + cell + label / 2), title, font=font, fill=(255, 255, 255), anchor="mm")
    sheet.save(target / "screens.png")
    print(f"Wrote {len(screens)} screens and screens.png to {target}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
