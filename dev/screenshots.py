#!/usr/bin/env python3
"""Turn the pictures saved by the preview tour into the images of the README.

    esphome -s tour true -s headless true run dev/preview.yaml
    python dev/screenshots.py en docs/images

Reads dev/.esphome/snapshots/tankwise-dial-preview/<language>-NN-<screen>.bmp and writes one
round PNG per screen plus a sheet with the 14 of them. Needs Pillow.
"""

from pathlib import Path
import sys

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


def main() -> int:
    language = sys.argv[1] if len(sys.argv) > 1 else "en"
    target = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "docs" / "images"
    target.mkdir(parents=True, exist_ok=True)
    screens = []
    for index, (name, title) in enumerate(SCREENS):
        path = SNAPSHOTS / f"{language}-{index:02d}-{name}.bmp"
        if not path.exists():
            print(f"Missing {path}: run the preview tour first", file=sys.stderr)
            return 1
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
