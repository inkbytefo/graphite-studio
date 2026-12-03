"""Regenerate the checked-in PNGs from the SVG sources using Inkscape."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1] / "resources"
ICONS = ROOT / "icons"
TILE = 64
COLUMNS = 8
SVG = "http://www.w3.org/2000/svg"


def render(source, destination, width):
    subprocess.run(
        ["inkscape", str(source), f"--export-filename={destination}", f"--export-width={width}"],
        check=True,
    )


def render_atlas():
    catalog = (ICONS / "catalog.inc").read_text(encoding="utf-8")
    names = re.findall(r'^GRAPHITE_ICON\(\w+, (\w+), "[^"]+"\)$', catalog, re.MULTILINE)
    if len(names) != len(set(names)) or set(names) != {p.stem for p in ICONS.glob("*.svg")}:
        raise ValueError("The icon catalog must list every SVG exactly once.")

    rows = (len(names) + COLUMNS - 1) // COLUMNS
    ET.register_namespace("", SVG)
    atlas = ET.Element(f"{{{SVG}}}svg", width=str(TILE * COLUMNS), height=str(TILE * rows))
    for index, name in enumerate(names):
        icon = ET.parse(ICONS / f"{name}.svg").getroot()
        icon.attrib.update(x=str(index % COLUMNS * TILE + 4), y=str(index // COLUMNS * TILE + 4),
                           width=str(TILE - 8), height=str(TILE - 8), stroke="#ffffff")
        atlas.append(icon)

    with tempfile.TemporaryDirectory() as temporary:
        source = Path(temporary) / "atlas.svg"
        ET.ElementTree(atlas).write(source, encoding="unicode")
        render(source, ROOT / "icons-atlas.png", TILE * COLUMNS)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--marks-only", action="store_true", help="Leave the editor tool atlas untouched.")
    if not parser.parse_args().marks_only:
        render_atlas()
    render(ROOT / "graphite_logo.svg", ROOT / "graphite_logo.png", 256)
    render(ROOT / "graphite-wordmark.svg", ROOT / "graphite-wordmark.png", 498)


if __name__ == "__main__":
    main()
