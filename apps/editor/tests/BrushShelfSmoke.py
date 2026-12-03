"""Native workspace brush shelf: default cards, favourites, and actual brush activation.

Run with a fresh 1440x900 X11 display, xdotool, tesseract and Pillow/XCB:
  python3 apps/editor/tests/BrushShelfSmoke.py GraphiteStudio graphite-agent evidence
"""
from pathlib import Path
import io
import json
import os
import subprocess
import sys
import time

from PIL import Image, ImageGrab


def smoke(editor, agent, out):
    out.mkdir(parents=True, exist_ok=True)
    assert not list(out.iterdir()), "Choose an empty evidence directory"
    fixture = out / "shelf.gsp"
    commands = [
        {"tool": "new_document", "arguments": {"name": "Shelf test", "width": 400, "height": 300}},
        {"tool": "save_document", "arguments": {
            "document_id": 1, "expected_revision": 1, "path": fixture.name}},
    ]
    lines = subprocess.run([agent, "--jsonl", out], check=True, text=True, capture_output=True,
                           timeout=20, input="".join(json.dumps(cmd) + "\n" for cmd in commands))
    assert all(line["ok"] for line in map(json.loads, lines.stdout.splitlines())), lines.stdout
    before = fixture.read_bytes()
    config = out / "config" / "graphite-studio"
    config.mkdir(parents=True)
    favorites = config / "brushes-v1" / "favorites-v1.txt"
    env = dict(os.environ, XDG_CONFIG_HOME=str(config.parent), XDG_CACHE_HOME=str(out / "cache"),
               XDG_DATA_HOME=str(out / "data"), GRAPHITE_BACKEND="vulkan")

    def xdo(*args):
        return subprocess.check_output(["xdotool", *map(str, args)], text=True, timeout=15).strip()

    def shot(name):
        png = out / (name + ".png")
        ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).save(png)
        return png

    def words(png, box):
        with Image.open(png) as image:
            crop = image.crop(box)
            crop = crop.resize((crop.width * 2, crop.height * 2), Image.Resampling.LANCZOS)
            packed = io.BytesIO()
            crop.save(packed, format="PNG")
        data = subprocess.check_output(["tesseract", "stdin", "stdout", "--psm", "11", "tsv"],
                                       input=packed.getvalue(), stderr=subprocess.DEVNULL, timeout=10).decode()
        rows = []
        for row in map(lambda line: line.split("\t"), data.splitlines()[1:]):
            if row[0] == "5":
                x, y, w, h = map(int, row[6:10])
                row[6:10] = [x//2 + box[0], y//2 + box[1], w//2, h//2]
                rows.append(row)
        return rows

    def find(rows, text):
        return next((row for row in rows if row[11].strip().lower() == text.lower()), None)

    def click_word(row):
        assert row, "Missing native label"
        x, y, w, h = map(int, row[6:10])
        xdo("mousemove", x + w//2, y + h//2, "click", 1)
        time.sleep(.5)

    for first in (True, False):
        if not first:
            favorites.parent.mkdir(exist_ok=True, parents=True)
            favorites.write_text("visible-layer-blend\n", encoding="utf-8")
        with (out / ("default.log" if first else "favorite.log")).open("wb") as log:
            process = subprocess.Popen([editor, fixture], env=env, stdout=log, stderr=log)
            try:
                wid = xdo("search", "--onlyvisible", "--sync", "--pid", process.pid,
                          "--name", "^Graphite Studio$").splitlines()[0]
                xdo("windowfocus", wid)
                time.sleep(3)
                initial = shot("workspace-before-shelf" if first else "workspace-before-favorite")
                click_word(find(words(initial, (175, 0, 1050, 30)), "Workspace"))
                menu = words(shot("workspace-menu"), (200, 24, 1080, 650))
                shelf = next((row for row in menu if row[11].strip().lower() == "shelf"), None)
                click_word(shelf)
                snapshot = shot("default-shelf" if first else "favorite-shelf")
                rows = words(snapshot, (1080, 65, 1439, 480))
                if first:
                    card = next((row for row in rows if "fine" in row[11].strip().lower()), None)
                    assert find(rows, "Starter") and card, "Starter shelf is not visible"
                    x, y, w, h = map(int, card[6:10])
                    with Image.open(snapshot) as image:
                        sample = image.convert("RGB").crop((x - 30, y + h + 4, x + w + 24, y + h + 22))
                        paper = sum(r > 210 and g > 190 and 150 < b < 230 and r - b > 21
                                    for r, g, b in sample.getdata())
                    assert paper > 75, "Brush card did not render the shared stroke thumbnail"
                else:
                    assert find(rows, "Favourites") and not any("fine" in row[11].lower() for row in rows), "Favourites did not replace the starter set"
                    card = next((row for row in rows if row[11].strip().lower().startswith("visible")), None)
                    assert card, "Favourite Visible-Layer Blend is not visible"
                    x, y, w, h = map(int, card[6:10])
                    xdo("mousemove", x + w//2, y + h//2, "click", 1)
                    time.sleep(.5)
                    options = words(shot("favorite-applied"), (0, 30, 1035, 76))
                    assert find(options, "Smudge") and find(options, "Visible"), (
                        "Shelf did not activate Smudge with visible-layer sampling")
                assert fixture.read_bytes() == before, "Selecting a brush changed the saved document"
            finally:
                process.terminate()
                process.wait(timeout=8)


if __name__ == "__main__":
    smoke(*[Path(arg).resolve() for arg in sys.argv[1:]])
