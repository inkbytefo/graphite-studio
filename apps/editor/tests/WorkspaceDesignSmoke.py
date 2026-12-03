"""Native X11 workspace test. See docs/desktop.md for invocation."""
import io
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import ImageGrab

binary, project, expected, output = [Path(arg).resolve() for arg in sys.argv[1:]]
original = project.read_bytes()
output.mkdir(parents=True, exist_ok=True)

def xd(*args):
    subprocess.run(["xdotool", *map(str, args)], check=True)

def key(chord, delay=.35):
    xd("key", "--delay", 130, chord)
    time.sleep(delay)

def ocr(img, rect, mode=(), psm=11):
    buf = io.BytesIO()
    img.crop(rect).save(buf, format="PNG")
    return subprocess.check_output(
        ["tesseract", "stdin", "stdout", "--psm", str(psm), *mode], input=buf.getvalue(),
        stderr=subprocess.DEVNULL).decode().lower()

def read(img, rect):
    return " ".join(ocr(img, rect).split())

def click_word(img, rect, word):
    for line in ocr(img, rect, ("tsv",)).splitlines()[1:]:
        fields = line.split("\t")
        if len(fields) == 12 and fields[11].strip(".…") == word:
            left, top, width, height = map(int, fields[6:10])
            xd("mousemove", rect[0]+left+width//2, rect[1]+top+height//2,
               "mousedown", 1, "sleep", ".13", "mouseup", 1)
            time.sleep(.4)
            return
    raise AssertionError(f"{word!r} not found: {read(img, rect)!r}")

for scale in (100, 150):
    dest = output / str(scale)
    settings = dest / "config/graphite-studio"
    settings.mkdir(parents=True, exist_ok=True)
    (settings / "accessibility-v1.txt").write_text(f"graphite-accessibility-v1\nscale {scale}\nfocus 1\n")
    with (dest / "app.log").open("wb") as log:
        app = subprocess.Popen([binary, project], env=dict(os.environ, XDG_CONFIG_HOME=str(settings.parent),
                               XDG_CACHE_HOME=str(dest / "cache")), stdout=log, stderr=log)
        try:
            window = subprocess.check_output(["timeout", "18", "xdotool", "search", "--onlyvisible",
                "--sync", "--pid", str(app.pid), "--name", "^Graphite Studio$"], text=True).splitlines()[0]
            xd("windowfocus", window)
            xd("mousemove", 12, 75)
            time.sleep(3.7)
            for w, h in ((1440, 900), (850, 550)):
                xd("windowsize", window, w, h)
                key("s", .7)
                img = ImageGrab.grab().crop((0, 0, w, h)).convert("RGB")
                img.save(dest / f"smudge-{w}.png")
                status = read(img, (w-310, h-44, w, h))
                assert "fit" in status and "100%" in status and "focus" in status, (scale, w, status)
                options = read(img, (0, 20, w, 93))
                assert "strength" in options and "size" in options, (scale, w, options)
                if w == 850 and scale == 150:
                    click_word(img, (0, 22, w, 93), "more")
                    img = ImageGrab.grab().crop((0, 0, w, h)).convert("RGB")
                    img.save(dest / "smudge-overflow.png")
                    popup = read(img, (586, 72, 840, 201))
                    source = ocr(img, (603, 108, 768, 149), psm=7)
                    assert "sampling source" in popup and "active layer" in source and "brush studio" in popup, (popup, source)
                    key("Escape")
                click_word(ImageGrab.grab(),
                           (w-310, h-44, w, h), "100%")
                assert "100%" in read(ImageGrab.grab(), (0, h-44, 175, h))
                click_word(ImageGrab.grab(), (w-310, h-44, w, h), "fit")
                key("m")
                img = ImageGrab.grab().crop((0, 0, w, h)).convert("RGB")
                assert "fill selection" not in read(img, (0, 20, w, 99)), (scale, w)
                key("ctrl+a")
                img = ImageGrab.grab().crop((0, 0, w, h)).convert("RGB")
                img.save(dest / f"selection-{w}.png")
                toolbar = read(img, (0, 20, w, 100))
                assert "deselect" in toolbar and "fill" in toolbar, (scale, w, toolbar)
                if w == 1440 and scale == 100:
                    click_word(img, (0, 22, w, 94), "make")
                    assert "mask" in read(ImageGrab.grab(), (0, h-42, 400, h))
                    key("ctrl+z")
                    assert "mask" not in read(ImageGrab.grab(), (0, h-42, 160, h))
                click_word(ImageGrab.grab(), (0, 20, w, 100), "deselect")
            click_word(ImageGrab.grab(), (600, 503, 850, 550), "focus")
            img = ImageGrab.grab().crop((0, 0, 850, 550)).convert("RGB")
            assert "docks" in read(img, (530, 499, 850, 550))
            key("F11")
            export = dest / "view-only.png"
            export.unlink(missing_ok=True)
            key("ctrl+alt+s", .6)
            key("ctrl+a", .1)
            xd("type", "--delay", 2, export)
            key("Return")
            for _ in range(50):
                if export.exists() and export.read_bytes() == expected.read_bytes():
                    break
                time.sleep(.2)
            assert export.read_bytes() == expected.read_bytes(), "Viewing controls changed export bytes"
            key("ctrl+q")
            assert app.wait(timeout=10) == 0
            assert project.read_bytes() == original
        finally:
            if app.poll() is None:
                app.terminate()
                app.wait(timeout=10)
print("Native workspace: 2 window sizes × 2 scales; contextual selection/mask/undo, focus and byte-exact PNG/GSP.")
