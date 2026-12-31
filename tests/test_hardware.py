"""Checks on the printed parts of hardware/.

Run with: pytest tests/test_hardware.py
"""

from __future__ import annotations

import re
import zipfile
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HARDWARE = ROOT / "hardware"
PARTS = ["tankwise-dial-mount", "tankwise-dial-drilling-template"]
IMAGES = ["mount-front.jpg", "mount-back.jpg", "template-front.jpg", "template-back.jpg"]

# Words a slicer or a design in Spanish would leave in the names and settings of a part, and
# the letters only Spanish has. Whole words, any case.
SPANISH = re.compile(
    r"[ñáéíóúü¿¡]|\b(soporte|plantilla|taladr\w*|pieza|cuerpo|boceto|relleno|capas?|paredes|boquilla|cama|"
    r"termo|pantalla|agujero|sin t[ií]tulo|nuevo|nueva|copia|montaje|altura|densidad)\b",
    re.IGNORECASE,
)


@pytest.mark.parametrize("part", PARTS)
def test_both_files_of_each_part_are_there(part):
    for extension in ("3mf", "stl"):
        path = HARDWARE / f"{part}.{extension}"
        assert path.is_file(), path.name
        assert path.stat().st_size > 10_000, path.name


@pytest.mark.parametrize("part", PARTS)
def test_the_3mf_opens_and_has_a_model(part):
    path = HARDWARE / f"{part}.3mf"
    assert zipfile.is_zipfile(path)
    with zipfile.ZipFile(path) as archive:
        assert archive.testzip() is None
        names = archive.namelist()
        assert "3D/3dmodel.model" in names
        assert "<mesh>" in archive.read("3D/3dmodel.model").decode("utf-8")


@pytest.mark.parametrize("part", PARTS)
def test_the_3mf_has_no_spanish_text(part):
    with zipfile.ZipFile(HARDWARE / f"{part}.3mf") as archive:
        for name in archive.namelist():
            assert not SPANISH.search(name), name
            text = archive.read(name).decode("utf-8")
            # The mesh is numbers: only what is written around it can be in a language
            text = re.sub(r"<(vertex|triangle)\b[^>]*/>", "", text)
            found = SPANISH.search(text)
            assert not found, f"{name}: '{found.group(0)}'"


@pytest.mark.parametrize("part", PARTS)
def test_the_stl_header_has_no_spanish_text(part):
    header = (HARDWARE / f"{part}.stl").read_bytes()[:80].decode("latin-1")
    assert not SPANISH.search(header), header


def test_the_spanish_check_finds_spanish():
    for text in ("Soporte del dial", "plantilla", "Relleno 60 %", "tamaño", "Sin título"):
        assert SPANISH.search(text), text
    for text in ("TankWise Dial mount", "TankWise Dial drilling template", "sparse_infill_density", "wall_loops"):
        assert not SPANISH.search(text), text


def test_the_pictures_are_there_and_linked():
    readme = (HARDWARE / "README.md").read_text(encoding="utf-8")
    for image in IMAGES:
        assert (ROOT / "docs" / "images" / image).is_file(), image
        assert f"../docs/images/{image}" in readme, image
    for part in PARTS:
        assert f"{part}.3mf" in readme and f"{part}.stl" in readme
    assert "(hardware/README.md)" in (ROOT / "README.md").read_text(encoding="utf-8")
