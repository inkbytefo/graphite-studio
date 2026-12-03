"""Native Linux smoke for one workspace and non-destructive optional tools.
Usage: python3 SingleWorkspaceSmoke.py GraphiteStudio source.gsp expected.png output-dir
Needs a fresh X11 display at 1440x900, xdotool, Tesseract, and Pillow with XCB.
"""
import io
import os
from pathlib import Path
import subprocess
import sys
import time
from PIL import ImageGrab

binary, project, expected, out = [Path(x).resolve() for x in sys.argv[1:]]
out.mkdir(parents=True, exist_ok=True)
config = out / "config/graphite-studio"
config.mkdir(parents=True, exist_ok=True)
old = {"theme-v1.txt": b"printroom\n", "workspace-printroom-v1.ini": b"; legacy theme\n",
       "workspace-v1.ini": b"; legacy default\n"}
for name, content in old.items():
    (config / name).write_bytes(content)
before = project.read_bytes()
env = dict(os.environ, XDG_CONFIG_HOME=str(config.parent), XDG_CACHE_HOME=str(out / "cache"))
app = subprocess.Popen([binary, project], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def xd(*args):
    subprocess.run(["xdotool", *map(str, args)], check=True)

def key(combo, pause=.34):
    xd("key", "--delay", "150", combo)
    time.sleep(pause)

def command(label):
    key("ctrl+k")
    xd("type", "--delay", "12", label)
    time.sleep(.25)
    key("Return", .65)

def shot(name, crop):
    img = ImageGrab.grab().convert("RGB")
    img.save(out / (name + ".png"))
    box = img.crop(crop)
    buf = io.BytesIO()
    box.save(buf, format="PNG")
    s = subprocess.run(["tesseract", "stdin", "stdout", "--psm", "11"], input=buf.getvalue(),
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True).stdout
    return " ".join(s.decode().lower().split())

try:
    w = subprocess.check_output(["timeout", "15", "xdotool", "search", "--onlyvisible", "--sync", "--pid", str(app.pid),
                                "--name", "^Graphite Studio$"], text=True).splitlines()[0]
    xd("windowfocus", w)
    xd("mousemove", "--window", w, "470", "13")
    time.sleep(3.8)
    xd("mousedown", 1, "sleep", ".12", "mouseup", 1)
    time.sleep(.4)
    menu = shot("01-workspace-menu", (400, 23, 830, 490))
    assert "brush shelf" in menu and "appearance" not in menu, menu
    key("Escape")
    command("Rulers and guides")
    guides = shot("02-guides", (65, 100, 1080, 200))
    assert "guide" in guides, guides
    command("Print proof")
    time.sleep(1)
    proof = shot("03-proof", (1100, 76, 1440, 405))
    assert "fitted area" in proof and "mm" in proof, proof
    command("Brush Shelf")
    shelf = shot("04-shelf", (1100, 76, 1440, 405))
    assert "starter" in shelf or "favourites" in shelf, shelf
    export = out / "view-only.png"
    export.unlink(missing_ok=True)
    key("ctrl+alt+s", .6)
    key("ctrl+a", .10)
    xd("type", "--delay", "3", export)
    key("Return")
    for _ in range(35):
        if export.exists() and export.stat().st_size:
            break
        time.sleep(.2)
    assert export.read_bytes() == expected.read_bytes()
    key("ctrl+q")
    app.wait(timeout=10)
    assert app.returncode == 0 and (config / "workspace-v3.ini").stat().st_size > 100
    assert all((config / name).read_bytes() == content for name, content in old.items())
    assert project.read_bytes() == before
    print("Single v3 workspace, preserved legacy settings, guides, proof and shelf; PNG/GSP unchanged.")
finally:
    if app.poll() is None:
        app.terminate()
        app.wait(timeout=10)
