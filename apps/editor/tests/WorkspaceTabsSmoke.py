"""Check the real editor's close-neighbor policy on a fresh 1440x900 X11 display.

Usage: python3 WorkspaceTabsSmoke.py GraphiteStudio output-dir
Requires xdotool and Pillow with XCB screenshot support.
"""
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image, ImageGrab

binary, output = map(lambda value: Path(value).resolve(), sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
colors = {"Red": (252, 32, 52), "Green": (33, 202, 85), "Blue": (40, 63, 241)}
for name, color in colors.items():
    Image.new("RGBA", (120, 90), (*color, 255)).save(output / (name + ".png"))

config = output / "config"
env = dict(os.environ, XDG_CONFIG_HOME=str(config), XDG_CACHE_HOME=str(output / "cache"))
with (output / "GraphiteStudio.log").open("w") as log:
    app = subprocess.Popen([binary, *(output / (name + ".png") for name in colors)], env=env,
                           stdout=log, stderr=subprocess.STDOUT)
    try:
        window = subprocess.check_output(["timeout", "15", "xdotool", "search", "--onlyvisible",
                                          "--sync", "--pid", str(app.pid), "--name", "^Graphite Studio$"],
                                         text=True).splitlines()[0]

        def xd(*args):
            subprocess.run(["xdotool", *map(str, args)], check=True)

        def capture(tag, color=None):
            wanted = colors.get(color)
            for _ in range(40):
                image = ImageGrab.grab().convert("RGB")
                rgb = image.getpixel((540, 425))
                # The welcome may show the same colored recent-project thumbnail.
                # Detect that the fixed left toolbar has actually disappeared.
                toolbar = image.crop((5, 100, 64, 200))
                welcome = all(low == high for low, high in toolbar.getextrema())
                if (wanted is None and welcome) or (
                        wanted is not None and not welcome and all(abs(a-b) < 4 for a, b in zip(rgb, wanted))):
                    image.save(output / (tag + ".png"))
                    return
                time.sleep(.15)
            image.save(output / (tag + "-failed.png"))
            raise AssertionError((tag, wanted, rgb))

        xd("windowfocus", window)
        xd("mousemove", "--window", window, 1350, 875)
        capture("01-last-opened", "Blue")
        time.sleep(2)
        xd("mousemove", "--window", window, 170, 90)
        time.sleep(.4)
        xd("mousedown", 1, "sleep", ".10", "mouseup", 1)
        time.sleep(.4)
        xd("mousemove", "--window", window, 1350, 875)
        capture("02-click-middle", "Green")
        xd("key", "--delay", "150", "ctrl+w")
        capture("03-close-selects-next", "Blue")
        xd("key", "--delay", "150", "ctrl+w")
        capture("04-close-selects-previous", "Red")
        xd("key", "--delay", "150", "ctrl+w")
        capture("05-close-last")
        xd("key", "--delay", "150", "ctrl+q")
        app.wait(timeout=10)
        assert app.returncode == 0
        print("Three startup documents, middle-tab activation, both close neighbors, and closing the last tab verified.")
    finally:
        if app.poll() is None:
            app.terminate()
            app.wait(timeout=10)
