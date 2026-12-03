"""Interactive Linux smoke: real BGFX pixels preview before Apply, Cancel does not paint.

Requires xdotool, Pillow with XCB, and a fresh 1440x900 virtual X11 display.
Example: xvfb-run -s '-screen 0 1440x900x24' python3 \
  apps/editor/tests/PaintDraftSmoke.py build/GraphiteStudio build/graphite-agent evidence
"""

from pathlib import Path
import json
import os
import subprocess
import sys
import time

from PIL import ImageChops, ImageGrab


def run(editor, agent, out):
    out.mkdir(parents=True, exist_ok=True)
    fixture = out / "PreviewSmoke.gsp"
    commands = (
        {"tool": "new_document", "arguments": {
            "name": "Draft preview smoke", "width": 400, "height": 300, "background": [231, 222, 207, 255]}},
        {"tool": "edit_document", "arguments": {
            "document_id": 1, "expected_revision": 1,
            "operations": [{"op": "layer.add", "kind": "raster", "name": "Paint here"}]}},
        {"tool": "save_document", "arguments": {
            "document_id": 1, "expected_revision": 2, "path": fixture.name, "overwrite": True}},
    )
    setup = subprocess.run([agent, "--jsonl", out], text=True, capture_output=True, check=True, timeout=30,
                           input="".join(json.dumps(command) + "\n" for command in commands))
    replies = [json.loads(line) for line in setup.stdout.splitlines()]
    assert len(replies) == len(commands) and all(reply["ok"] for reply in replies), replies

    def xdo(*args):
        return subprocess.check_output(["xdotool", *(str(arg) for arg in args)], text=True, timeout=15).strip()

    def frame():
        time.sleep(.40)

    def key(chord):
        xdo("key", "--delay", "100", chord)
        frame()

    def move(x, y):
        xdo("mousemove", "--window", wid, x, y)
        frame()

    def drag(*points):
        move(*points[0])
        xdo("mousedown", 1)
        frame()
        for point in points[1:]:
            move(*point)
        xdo("mouseup", 1)
        frame()

    def capture(name):
        # Explicit X display is necessary in TCP-only sandbox Xvfb configurations.
        image = ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).convert("RGB")
        assert image.size == (1440, 900), "Use an isolated 1440x900 display"
        image.save(out / f"{name}.png")
        return image

    env = dict(os.environ, XDG_CONFIG_HOME=str(out / "config"), XDG_CACHE_HOME=str(out / "cache"),
               XDG_DATA_HOME=str(out / "data"), GRAPHITE_BACKEND=os.environ.get("GRAPHITE_BACKEND", "vulkan"))
    with (out / "editor.log").open("wb") as log:
        process = subprocess.Popen([editor, fixture], env=env, stdout=log, stderr=log)
        try:
            wid = xdo("search", "--onlyvisible", "--sync", "--pid", process.pid,
                      "--name", "^Graphite Studio$").splitlines()[0]
            xdo("windowfocus", wid)
            time.sleep(1.6)
            # Keep the gradient selection active for the preview/commit comparison.
            key("l")
            drag((380, 295), (680, 295), (680, 505), (380, 505), (381, 296))
            key("g")
            move(700, 510)
            base = capture("gradient-base")
            drag((400, 380), (660, 380))
            move(700, 510)
            draft = capture("gradient-draft")
            key("Escape")
            cancel = capture("gradient-cancel")
            drag((400, 380), (660, 380))
            move(700, 510)
            key("Return")
            applied = capture("gradient-applied")
            # No guide or animated selection border crosses this interior region.
            roi = (410, 310, 650, 360)
            assert ImageChops.difference(base.crop(roi), cancel.crop(roi)).getbbox() is None, "gradient cancel changed pixels"
            assert ImageChops.difference(draft.crop(roi), applied.crop(roi)).getbbox() is None, "gradient draft != commit"
            assert ImageChops.difference(base.crop(roi), draft.crop(roi)).getbbox() == (0, 0, 240, 50), "no actual gradient"
            assert draft.getpixel((337, 350)) == base.getpixel((337, 350)), "draft leaked beyond selection"

            key("ctrl+d")
            key("p")
            move(815, 690)
            base = capture("curve-base")

            def form_curve():
                drag((440, 650), (765, 650))
                drag((548, 650), (530, 520))
                drag((657, 650), (670, 510))
                move(815, 690)

            form_curve()
            draft = capture("curve-draft")
            key("Escape")
            cancel = capture("curve-cancel")
            form_curve()
            key("Return")
            applied = capture("curve-applied")
            key("ctrl+z")
            undone = capture("curve-undo")
            roi = (425, 510, 780, 665)
            baseline = base.crop(roi)
            assert ImageChops.difference(baseline, cancel.crop(roi)).getbbox() is None, "curve cancel changed pixels"
            assert ImageChops.difference(baseline, undone.crop(roi)).getbbox() is None, "curve did not undo in one step"
            def pixels(image):
                get_data = getattr(image, "get_flattened_data", None)
                return get_data() if get_data else image.getdata()

            changes = [(preview, final) for initial, preview, final in zip(
                pixels(baseline), pixels(draft.crop(roi)), pixels(applied.crop(roi))) if initial != final]
            matching = sum(preview == final for preview, final in changes)
            assert len(changes) > 1000 and matching / len(changes) > .60, (len(changes), matching)
            print(f"Gradient preview equals Apply inside selection; Cancel leaves pixels untouched. "
                  f"Curved brush: {matching}/{len(changes)} changed pixels already visible before Apply "
                  "(remainder = guides); Cancel and single Undo leave the same baseline.")
        finally:
            process.terminate()
            process.wait(timeout=10)


if __name__ == "__main__":
    run(*[Path(arg).resolve() for arg in sys.argv[1:]])
