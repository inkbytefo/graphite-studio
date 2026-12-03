"""Native X11 theme smoke. Dependencies: xdotool, Tesseract, Pillow with XCB.
Usage: python3 WorkspaceThemeSmoke.py GraphiteStudio source.gsp expected.png output-dir
Use a fresh Xvfb display at 1440x900, Linux software Vulkan or OpenGL.
"""
import csv
import hashlib
import io
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image, ImageGrab

binary, project, expected, output = map(lambda n: Path(n).resolve(), sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
config = output / "config"
config.mkdir(exist_ok=True)
pref = config / "graphite-studio/theme-v1.txt"
env = dict(os.environ, XDG_CONFIG_HOME=str(config), XDG_CACHE_HOME=str(output / "cache"))
expected_hash = hashlib.sha256(project.read_bytes()).digest()
window = None
process = None

def xd(*args):
    return subprocess.check_output(["xdotool", *map(str, args)], text=True).strip()

def launch():
    global process, window
    process = subprocess.Popen([binary, project], env=env, stdout=subprocess.DEVNULL)
    window = subprocess.check_output(["timeout", "15", "xdotool", "search", "--onlyvisible",
                                      "--sync", "--pid", str(process.pid), "--name", "^Graphite Studio$"],
                                     text=True).splitlines()[0]
    xd("windowfocus", window)
    time.sleep(3)

def move(x, y):
    xd("mousemove", "--window", window, x, y)
    time.sleep(.48)

def click(x, y):
    move(x, y)
    xd("mousedown", 1, "sleep", ".10", "mouseup", 1)
    time.sleep(.38)

def shot():
    return ImageGrab.grab()

def locate(label, box=None, save=None):
    full = shot()
    image = full.crop(box) if box else full
    if save:
        full.save(output / save)
    image = image.resize((image.width * 2, image.height * 2), Image.Resampling.LANCZOS)
    data = io.BytesIO()
    image.save(data, "PNG")
    tsv = subprocess.run(["tesseract", "stdin", "stdout", "--psm", "11", "tsv"],
                         input=data.getvalue(), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         check=True).stdout.decode()
    rows = list(csv.DictReader(tsv.splitlines(), delimiter="\t"))
    words = label.lower().split()
    visible = [r for r in rows if r.get("text", "").strip()]
    for i in range(len(visible) + 1 - len(words)):
        terms = visible[i:i+len(words)]
        if [r["text"].strip(":…,.").lower() for r in terms] != words:
            continue
        first = terms[0]
        left, top = int(first["left"]), int(first["top"])
        right = max(int(r["left"])+int(r["width"]) for r in terms)
        bottom = max(int(r["top"])+int(r["height"]) for r in terms)
        return ((left+right)//4+(box[0] if box else 0), (top+bottom)//4+(box[1] if box else 0))
    full.save(output / ("lookup-failed-" + label.replace(" ", "-") + ".png"))
    raise AssertionError((label, [r["text"] for r in visible]))

def choose(label, key):
    click(*locate("Workspace", (280, 0, 790, 35)))
    move(*locate("Appearance", (270, 24, 805, 440)))
    box = (625, 128, 1125, 425)
    second = locate("Atelier", box, "appearance-menu.png")
    third = locate("Blueprint", box)
    row = ["Silent Orbit", "Atelier", "Blueprint", "Printroom", "Signal"].index(label)
    click(second[0], second[1] + (third[1] - second[1]) * (row - 1))
    time.sleep(1.3)
    assert pref.read_text().strip() == key

def export(name):
    file = output / (name + ".png")
    file.unlink(missing_ok=True)
    xd("key", "--delay", "150", "ctrl+alt+s")
    time.sleep(.65)
    xd("key", "ctrl+a")
    xd("type", "--delay", "1", str(file))
    xd("key", "Return")
    for _ in range(36):
        if file.is_file() and file.stat().st_size:
            break
        time.sleep(.2)
    assert file.read_bytes() == expected.read_bytes(), name
    time.sleep(.6)

def quit_clean():
    xd("key", "--delay", "150", "ctrl+q")
    try:
        process.wait(timeout=4)
    except subprocess.TimeoutExpired:
        click(*locate("File", (135, 0, 330, 33)))
        click(*locate("Quit Graphite Studio", (135, 32, 630, 560)))
        process.wait(timeout=8)

try:
    launch()
    move(1000, 885)
    shot().save(output / "01-Silent-Orbit.png")
    choose("Atelier", "atelier")
    locate("Brush shelf", (0, 390, 1320, 880))
    move(1000, 885)
    shot().save(output / "02-Atelier.png")

    choose("Blueprint", "blueprint")
    locate("Guides", (0, 50, 1120, 300))
    locate("Position X", (1080, 100, 1440, 320))
    move(1000, 885)
    shot().save(output / "03-Blueprint.png")

    choose("Printroom", "printroom")
    locate("Fitted area", (1037, 110, 1440, 330))
    threshold = locate("Ink threshold", (1037, 110, 1440, 330))
    proof = shot().crop((1180, 420, 1300, 525)).convert("RGB")
    gray_values = {r for r, g, b in zip(*[band.tobytes() for band in proof.split()]) if r == g == b}
    assert len(gray_values) > 20, "the initial proof must contain actual grayscale pixels"
    click(*threshold)
    threshold_shot = shot()
    ink = threshold_shot.crop((1180, 442, 1300, 525)).convert("RGB")
    assert set(zip(*[band.tobytes() for band in ink.split()])) == {(0, 0, 0), (255, 255, 255)}
    threshold_shot.save(output / "printroom-threshold.png")
    click(*threshold)
    move(1000, 885)
    shot().save(output / "04-Printroom.png")
    export("printroom-export")

    choose("Signal", "signal")
    locate("Brush", (0, 80, 170, 810))
    locate("Selected", (1030, 240, 1440, 850))
    move(1000, 885)
    shot().save(output / "05-Signal.png")
    quit_clean()
    launch()
    locate("Brush", (0, 80, 170, 810))
    assert pref.read_text().strip() == "signal"
    choose("Silent Orbit", "silent-orbit")
    export("original-theme-export")
    move(1000, 885)
    shot().save(output / "restored-silent-orbit.png")
    quit_clean()
    assert len(list((config / "graphite-studio").glob("workspace*-v1.ini"))) == 5
    assert hashlib.sha256(project.read_bytes()).digest() == expected_hash
    print("Five live layouts, theme restart and byte-identical exports verified.")
finally:
    if process is not None and process.poll() is None:
        process.terminate()
        process.wait(timeout=10)
