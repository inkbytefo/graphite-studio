"""Probe the real Linux editor with asymmetric source pixels.
Usage: python3 CanvasNavigationSmoke.py GraphiteStudio graphite-agent output-dir
Requires X11 at 1440x900, xdotool, and Pillow with XCB support.
"""
import json
import os
from pathlib import Path
from statistics import mean
import subprocess
import sys
import time
from PIL import Image, ImageDraw, ImageGrab

editor, agent, root = [Path(x).resolve() for x in sys.argv[1:]]
root.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, XDG_CONFIG_HOME=str(root / "config"), XDG_CACHE_HOME=str(root / "cache"))
source = Image.new("RGBA", (120, 80), (240, 240, 240, 255))
colors = {"R": (241, 19, 53), "G": (27, 217, 58), "B": (24, 73, 226), "Y": (236, 215, 24)}
centers = {"R": (20, 20), "G": (100, 20), "B": (20, 60), "Y": (100, 60)}
draw = ImageDraw.Draw(source)
for name, (x, y) in centers.items():
    draw.rectangle((x-7, y-7, x+6, y+6), fill=(*colors[name], 255))
source.save(root / "source.png")
commands = [
    {"tool": "open_document", "arguments": {"path": "source.png"}},
    {"tool": "save_document", "arguments": {"document_id": 1, "expected_revision": 1,
                                             "path": "Navigation.gsp", "overwrite": True}},
    {"tool": "export_image", "arguments": {"document_id": 1, "expected_revision": 1,
                                            "path": "baseline.png", "overwrite": True}},
]
out = subprocess.run([agent, "--jsonl", root], input="\n".join(map(json.dumps, commands))+"\n",
                     text=True, capture_output=True, check=True, env=env)
assert all(x["ok"] for x in map(json.loads, out.stdout.splitlines())), out.stdout
expected = (root / "baseline.png").read_bytes()
original = (root / "Navigation.gsp").read_bytes()

def xd(*args):
    subprocess.run(["xdotool", *map(str, args)], check=True)

def key(combo, delay=.26):
    xd("key", "--delay", "125", combo)
    time.sleep(delay)

def move(x, y):
    xd("mousemove", "--window", window, round(x), round(y))

def click(x, y):
    move(x, y)
    xd("mousedown", 1, "sleep", ".12", "mouseup", 1)
    time.sleep(.42)

def measure(tag):
    picture = ImageGrab.grab().convert("RGB")
    picture.save(root / (tag + ".png"))
    x0, y0, x1, y1 = 74, 109, 1100, 857
    pix = picture.load()
    points = {k: [] for k in colors}
    by_color = {rgb: k for k, rgb in colors.items()}
    for y in range(y0, y1, 2):
        for x in range(x0, x1, 2):
            name = by_color.get(pix[x, y])
            if name:
                points[name].append((x, y))
    assert all(len(p) >= 30 for p in points.values()), [(k, len(v)) for k, v in points.items()]
    return {k: tuple(map(mean, zip(*p))) for k, p in points.items()}

def export(name):
    path = root / (name+".png")
    path.unlink(missing_ok=True)
    key("ctrl+alt+s", .6)
    key("ctrl+a", .13)
    xd("type", "--delay", "4", path)
    key("Return", .2)
    for i in range(40):
        if path.exists() and path.stat().st_size:
            return path
        time.sleep(.2)
    raise AssertionError(f"Export did not appear: {path}")

with (root / "editor.log").open("w") as log:
    app = subprocess.Popen([editor, root / "Navigation.gsp"], stdout=log, stderr=subprocess.STDOUT, env=env)
    try:
        window = subprocess.check_output(["timeout", "15", "xdotool", "search", "--onlyvisible", "--sync",
                                          "--pid", str(app.pid), "--name", "^Graphite Studio$"],
                                         text=True).splitlines()[0]
        xd("windowfocus", window)
        move(1101, 864)
        time.sleep(3.8)
        upright = measure("01-upright")
        assert upright["R"][0] < upright["G"][0] and upright["R"][1] < upright["B"][1], upright
        key("F4")
        flipped = measure("02-flipped")
        assert flipped["R"][0] > flipped["G"][0] and flipped["R"][1] < flipped["B"][1], flipped
        for _ in range(6):
            key("alt+period")
        combined = measure("03-flipped-rotated")
        assert combined["R"][1] > combined["G"][1] and combined["R"][0] > combined["B"][0], combined
        assert abs(combined["R"][0]-combined["G"][0]) < 3, combined
        assert export("04-view-only-export").read_bytes() == expected
        # Project a known source pixel from three color-marker centers. This is
        # independent of the implementation's viewport geometry and scroll state.
        r, g, b = [combined[k] for k in "RGB"]
        screen = tuple(r[i] + (g[i]-r[i])*50/80 + (b[i]-r[i])*25/40 for i in range(2))
        key("b")
        click(*screen)
        edited = Image.open(export("05-mark-in-source")).convert("RGBA")
        assert max(edited.getpixel((70, 45))[:3]) < 170, edited.getpixel((70, 45))
        assert edited.getpixel((20, 20))[:3] == colors["R"], "unrelated source corner changed"
        key("ctrl+z")
        assert export("06-after-undo").read_bytes() == expected
        assert (root / "Navigation.gsp").read_bytes() == original
        key("ctrl+q")
        app.wait(timeout=10)
        assert app.returncode == 0
        print("Mirror and 90° composition, source-coordinate paint, exact undo, and unchanged PNG/GSP passed.")
    finally:
        if app.poll() is None:
            app.terminate()
            app.wait(timeout=10)
