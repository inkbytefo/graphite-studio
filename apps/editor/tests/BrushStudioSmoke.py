"""Real Linux GUI Brush Studio round-trip and pad-isolation smoke.

Requires xdotool, Pillow/XCB, and a fresh 1440x900 virtual X11 display.
  xvfb-run -s '-screen 0 1440x900x24' python3 apps/editor/tests/BrushStudioSmoke.py \
    build/GraphiteStudio build/graphite-agent evidence
"""
from contextlib import contextmanager
from pathlib import Path
import json
import os
import subprocess
import sys
import time

from PIL import ImageGrab


def smoke(editor, agent, out):
    out.mkdir(parents=True, exist_ok=True)
    assert not any(out.iterdir()), "Choose an empty evidence directory"
    fixture = out / "StudioSmoke.gsp"
    commands = [
        {"tool": "new_document", "arguments": {
            "name": "Brush Studio isolation", "width": 400, "height": 300, "background": [231, 222, 207, 255]}},
        {"tool": "save_document", "arguments": {
            "document_id": 1, "expected_revision": 1, "path": fixture.name, "overwrite": True}},
    ]
    setup = subprocess.run([agent, "--jsonl", out], text=True, capture_output=True, check=True, timeout=30,
                           input="".join(json.dumps(command) + "\n" for command in commands))
    replies = [json.loads(line) for line in setup.stdout.splitlines()]
    assert len(replies) == len(commands) and all(reply["ok"] for reply in replies), replies

    env = dict(os.environ, XDG_CONFIG_HOME=str(out / "config"), XDG_CACHE_HOME=str(out / "cache"),
               XDG_DATA_HOME=str(out / "data"), GRAPHITE_BACKEND="vulkan")

    def xdo(*args):
        return subprocess.check_output(["xdotool", *map(str, args)], text=True, timeout=15).strip()

    @contextmanager
    def launch(name):
        with (out / f"{name}.log").open("wb") as log:
            process = subprocess.Popen([editor, fixture], env=env, stdout=log, stderr=log)
            try:
                wid = xdo("search", "--onlyvisible", "--sync", "--pid", process.pid,
                          "--name", "^Graphite Studio$").splitlines()[0]
                xdo("windowfocus", wid)
                time.sleep(1.4)
                yield wid
                assert process.poll() is None, f"Graphite exited during {name}"
            finally:
                if process.poll() is None:
                    process.terminate()
                process.wait(timeout=10)

    def capture(name):
        image = ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).convert("RGB")
        assert image.size == (1440, 900), "Use an isolated 1440x900 display"
        image.save(out / f"{name}.png")
        return image

    def key(chord):
        xdo("key", "--delay", "100", chord)
        time.sleep(.42)

    def click(wid, x, y):
        xdo("mousemove", "--window", wid, x, y, "click", 1)
        time.sleep(.42)

    def type_field(value):
        key("ctrl+a")
        xdo("type", "--delay", "13", value)
        time.sleep(.30)
        key("Return")

    def matching_files(pattern):
        return sorted((out / "config").rglob(pattern))

    clean_project = fixture.read_bytes()
    with launch("first-launch") as wid:
        xdo("mousemove", "--window", wid, 1040, 40)
        time.sleep(.20)
        canvas = capture("canvas-before")
        key("shift+b")
        base = capture("brush-studio")
        # A white paper pad and the coloured smudge stripe are visible.
        assert base.getpixel((680, 610))[0] > 200
        assert base.getpixel((385, 600))[0] < 100
        xdo("mousemove", "--window", wid, 570, 602, "mousedown", 1)
        for x, y in ((603, 630), (646, 598), (684, 620), (723, 598)):
            xdo("mousemove", "--window", wid, x, y)
            time.sleep(.12)
        xdo("mouseup", 1)
        time.sleep(.5)
        painted = capture("painted-pad")
        region = (558, 563, 742, 675)
        assert painted.crop(region).tobytes() != base.crop(region).tobytes(), "test pad did not paint"
        click(wid, 420, 504)
        cleared = capture("cleared-pad")
        assert cleared.crop(region).tobytes() == base.crop(region).tobytes(), "Clear pad did not reset paper"

        click(wid, 503, 196)
        favorites = matching_files("favorites-v1.txt")
        assert len(favorites) == 1 and favorites[0].read_text().strip() == "fine-liner"

        click(wid, 362, 231)
        type_field("Smoke Brush")
        presets = matching_files("user-smoke-brush.gbrush")
        assert len(presets) == 1, "named duplicate was not persisted"

        portable = out / "portable.gbrush"
        capture("duplicated-recipe")
        click(wid, 480, 230)
        capture("export-dialog")
        type_field(str(portable))
        capture("export-result")
        assert portable.read_bytes() == presets[0].read_bytes(), "portable archive differs from selected recipe"

        click(wid, 136, 276)
        type_field(str(portable))
        assert len(matching_files("user-smoke-brush-2.gbrush")) == 1, "portable preset did not import"
        capture("imported-recipe")
        key("shift+b")
        xdo("mousemove", "--window", wid, 1040, 40)
        time.sleep(.20)
        after = capture("canvas-after")
        full_canvas = (154, 151, 1042, 820)
        assert canvas.crop(full_canvas).tobytes() == after.crop(full_canvas).tobytes(), "pad changed canvas pixels"
        assert fixture.read_bytes() == clean_project, "pad or recipe edits changed the project file"

    with launch("second-launch") as wid:
        key("shift+b")
        click(wid, 95, 242)
        favorites_only = capture("reopened-favourites")
        # All active rows in this test are thumbnails on warm paper. The first
        # survives a restart; the second is filtered out.
        assert favorites_only.getpixel((100, 330))[0] > 195
        assert favorites_only.getpixel((100, 400))[0] < 100
        click(wid, 95, 242)
        click(wid, 168, 174)
        xdo("type", "--delay", "30", "Smoke Brush")
        time.sleep(.42)
        library = capture("reopened-custom-presets")
        assert library.getpixel((100, 330))[0] > 195 and library.getpixel((100, 400))[0] > 195
        print("Native Brush Studio: rendered thumbnails, isolated pad, favourite reload, named duplicate, "
              "byte-identical .gbrush export, reimport, and persisted custom recipes.")


if __name__ == "__main__":
    smoke(*[Path(arg).resolve() for arg in sys.argv[1:]])
