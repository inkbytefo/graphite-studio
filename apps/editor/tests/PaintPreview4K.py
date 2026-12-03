"""Benchmark a real three-layer masked gradient in the Linux editor.

Run each build with the same DISPLAY size, backend and fixture parameters. For example:
  xvfb-run -s '-screen 0 1440x900x24' python3 apps/editor/tests/PaintPreview4K.py \
    build/GraphiteStudio build/graphite-agent proof-4k --samples 5
Add --width 1920 --height 1080 for the comparable 1080p control. For the legacy 4K
build, --expect-guides records the old budget rejection without treating it as a
latency result. Requires xdotool, Pillow/XCB and Linux /proc reporting.

Latency includes native input delivery, painting, rendering and a screen readback
poll; it is not GPU render time. Process RSS includes CPU and any resident mapped
memory; it is not a measure of dedicated VRAM.
"""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import time

from PIL import ImageGrab


def generate(agent, folder, width, height):
    project = folder / "ThreeLayers.gsp"
    edits = [
        {"op": "layer.add", "kind": "raster", "name": "Midground"},
        {"op": "selection.all"},
        {"op": "selection.fill", "color": [.09, .29, .49, .85]},
        {"op": "layer.add", "kind": "raster", "name": "Warm glaze"},
        {"op": "selection.fill", "color": [.91, .65, .22, .90]},
        {"op": "selection.clear"},
    ]
    requests = [
        {"tool": "new_document", "arguments": {"name": "Three layer preview benchmark",
            "width": width, "height": height, "background": [236, 230, 205, 255]}},
        {"tool": "edit_document", "arguments": {"document_id": 1, "expected_revision": 1, "operations": edits}},
        {"tool": "save_document", "arguments": {"document_id": 1, "expected_revision": 2,
            "path": project.name, "overwrite": True}},
    ]
    run = subprocess.run([agent, "--jsonl", folder], input="".join(json.dumps(r) + "\n" for r in requests),
                         text=True, capture_output=True, timeout=90, check=True)
    replies = [json.loads(line) for line in run.stdout.splitlines()]
    assert len(replies) == len(requests) and all(r["ok"] for r in replies), replies
    return project


def benchmark(editor, agent, folder, width, height, samples, expect_guides, backend):
    folder.mkdir(parents=True, exist_ok=True)
    project = generate(agent, folder, width, height)
    patch = (445, 290, 525, 320)  # Inside selection, away from handles and guides.
    outside = (895, 292, 925, 320)  # Outside the selected rectangle.
    env = dict(os.environ, XDG_CONFIG_HOME=str(folder / "config"), XDG_CACHE_HOME=str(folder / "cache"),
               XDG_DATA_HOME=str(folder / "data"), GRAPHITE_BACKEND=backend)

    def capture(name=None):
        image = ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).convert("RGB")
        assert image.size == (1440, 900), "Use an isolated 1440x900 display"
        if name:
            image.save(folder / f"{name}.png")
        return image

    def rss(pid):
        status = Path(f"/proc/{pid}/status").read_text().splitlines()
        return {line.split(":", 1)[0]: int(line.split()[1]) for line in status
                if line.startswith(("VmRSS:", "VmHWM:"))}

    def xdo(*args):
        return subprocess.check_output(["xdotool", *map(str, args)], text=True, timeout=15).strip()

    with (folder / "editor.log").open("wb") as log:
        process = subprocess.Popen([editor, project], env=env, stdout=log, stderr=log)
        try:
            wid = xdo("search", "--onlyvisible", "--sync", "--pid", process.pid,
                      "--name", "^Graphite Studio$").splitlines()[0]
            xdo("windowfocus", wid)
            time.sleep(1.55)
            # Click the visible "+ Mask" button; no command palette/typing focus race.
            xdo("mousemove", "--window", wid, 1240, 452, "click", 1)
            time.sleep(1.1)
            # The mask is selected by the command and starts fully opaque.
            xdo("key", "m")
            time.sleep(.25)
            xdo("mousemove", "--window", wid, 260, 230, "mousedown", 1)
            time.sleep(.25)
            xdo("mousemove", "--window", wid, 870, 675)
            time.sleep(.25)
            xdo("mouseup", 1)
            time.sleep(.35)
            xdo("key", "g")
            time.sleep(.65)
            baseline = capture("selected-mask-before")
            baseline_patch = baseline.crop(patch).tobytes()
            assert baseline.getpixel((475, 305))[0] > 160, "Mask fixture canvas is hidden by unrelated UI"
            pre = rss(process.pid)

            def wait_patch(previous, seconds=5.0, started=None):
                started = started if started is not None else time.monotonic()
                expires = started + seconds
                while time.monotonic() < expires:
                    image = capture()
                    if image.crop(patch).tobytes() != previous:
                        return image, round((time.monotonic() - started) * 1000, 1)
                    time.sleep(.015)
                return None, None

            def begin():
                xdo("mousemove", "--window", wid, 350, 390, "mousedown", 1)
                time.sleep(.20)
                started = time.monotonic()
                xdo("mousemove", "--window", wid, 680, 390)
                return started

            first, first_ms = wait_patch(baseline_patch, started=begin())
            if first is not None:
                first.save(folder / "first-visible-draft.png")
            expected = []
            update_ms = []
            preview_rss = None
            if expect_guides:
                assert first is None, "This build produced a live preview despite --expect-guides"
                xdo("mouseup", 1)
                capture("guides-only")
            else:
                assert first is not None, "No image update during first drag (only guides or viewport wrong)"
                previous = first.crop(patch).tobytes()
                for i in range(samples):
                    time.sleep(.22)
                    started = time.monotonic()
                    xdo("mousemove", "--window", wid, 785 if i % 2 == 0 else 680, 390)
                    changed, latency = wait_patch(previous, started=started)
                    assert changed is not None, f"No image update for moved handle {i + 1}"
                    previous = changed.crop(patch).tobytes()
                    update_ms.append(latency)
                    expected.append(rss(process.pid))
                xdo("mouseup", 1)
                time.sleep(.36)
                draft = capture("draft")
                preview_rss = rss(process.pid)
                assert draft.crop(outside).tobytes() == baseline.crop(outside).tobytes()

            xdo("key", "Escape")
            time.sleep(.5)
            cancelled = capture("cancelled")
            assert cancelled.crop(patch).tobytes() == baseline_patch, "Cancelling changed document pixels"

            begin()
            if not expect_guides:
                assert wait_patch(baseline_patch)[0] is not None, "Cannot recreate draft"
                if samples % 2 != 0:
                    xdo("mousemove", "--window", wid, 785, 390)
                    time.sleep(.65)
            xdo("mouseup", 1)
            time.sleep(.45)
            xdo("key", "Return")
            applied, _ = wait_patch(baseline_patch)
            assert applied is not None, "Mask Apply did not change pixels"
            time.sleep(.4)
            applied = capture("applied")
            assert applied.crop(outside).tobytes() == baseline.crop(outside).tobytes()
            if not expect_guides:
                assert applied.crop(patch).tobytes() == draft.crop(patch).tobytes(), "Draft != Apply in pixel patch"

            result = {"size": [width, height], "layers": 3, "target": "selected raster mask",
                "backend": backend, "guides_only": expect_guides,
                "first_visible_update_ms": first_ms, "handle_updates_ms": update_ms,
                "handle_median_ms": statistics.median(update_ms) if update_ms else None,
                "before_draft_kib": pre, "preview_kib": preview_rss,
                "peak_preview_rss_kib": max((now["VmRSS"] for now in expected), default=None),
                "off_guide_preview_apply_bytes_equal": len(applied.crop(patch).tobytes()) if not expect_guides else None,
                "outside_selection_and_cancel_unchanged": True}
            (folder / "metrics.json").write_text(json.dumps(result, indent=2) + "\n")
            print(json.dumps(result, indent=2))
        finally:
            process.terminate()
            process.wait(timeout=10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("editor", type=Path)
    parser.add_argument("agent", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--width", type=int, default=3840)
    parser.add_argument("--height", type=int, default=2160)
    parser.add_argument("--samples", type=int, default=5)
    parser.add_argument("--expect-guides", action="store_true")
    parser.add_argument("--backend", default="vulkan")
    args = parser.parse_args()
    benchmark(args.editor.resolve(), args.agent.resolve(), args.evidence.resolve(), args.width,
              args.height, args.samples, args.expect_guides, args.backend)
