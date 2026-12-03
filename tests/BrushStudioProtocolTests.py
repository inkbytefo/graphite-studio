"""Shared preset and new motor options through the agent's documented entry point."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

gpu = "--gpu" in sys.argv[2:]
binary = str(Path(sys.argv[1]).resolve())
expected = {"fine-liner", "technical-pen", "pressure-ink", "pepper-shader", "whip-shader", "soft-airbrush",
            "graphite-hb", "charcoal", "dry-bristle", "soft-blender", "texture-blender", "visible-layer-blend"}

with tempfile.TemporaryDirectory() as directory:
    with subprocess.Popen([binary, "--jsonl", directory], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as agent:
        def call(tool, **arguments):
            agent.stdin.write(json.dumps({"tool": tool, "arguments": arguments}) + "\n")
            agent.stdin.flush()
            return json.loads(agent.stdout.readline())

        def ok(tool, **arguments):
            response = call(tool, **arguments)
            assert response["ok"], response
            return response["result"]

        presets = ok("list_brush_presets")["presets"]
        assert {p["id"] for p in presets} == expected
        assert len(presets) == 12 and len({p["family"] for p in presets}) == 4
        merged = next(p for p in presets if p["id"] == "visible-layer-blend")
        assert merged["operation"] == "brush.smudge" and merged["sample"] == "visible_layers"
        doc = ok("new_document", name="Brush Studio protocol", width=128, height=96, background=[0, 0, 0, 0])
        did, revision = doc["document_id"], doc["revision"]
        def editing(tool, operation):
            return call(tool, document_id=did, expected_revision=revision, operations=[operation])
        ink = {"op": "brush.stroke", "preset": "pepper-shader", "size": 24,
               "points": [[18, 32, .3], [37, 42, .8], [62, 35, 1], [92, 51, .42]],
               "dynamics": {"seed": 118, "jitter_size": .48, "jitter_opacity": .45,
                   "opacity_curve": [0, .4, .82, 1], "flow_curve": [0, .55, .90, 1],
                   "taper_start": 9, "taper_end": 18, "follow_direction": True}}
        if gpu:
            def preview(op):
                r = editing("preview_edit", op)
                assert r["ok"] and r["result"]["draft"], r
                return r
            first = preview(ink)
            assert preview(ink) == first and ok("inspect_document")["revision"] == revision
            changed_seed = dict(ink, dynamics=dict(ink["dynamics"], seed=119))
            assert preview(changed_seed) != first
        for wrong in [
                dict(ink, preset="nonexistent"),
                dict(ink, preset="soft-blender"),
                dict(ink, preset_file="../outside.gbrush"),
                dict(ink, dynamics={"size_curve": [1, 1]}),
                dict(ink, dynamics={"seed": 4294967296}),
                dict(ink, dynamics={"angle": 900})]:
            r = editing("edit_document", wrong)
            assert not r["ok"] and r["error_code"] == "invalid_edit", r
            assert ok("inspect_document") == doc
        r = editing("edit_document", ink)
        assert r["ok"] and r["result"]["history_index"] == doc["history_index"] + 1, r
        revision = r["result"]["revision"]
        erase = {"op": "brush.stroke", "preset": "technical-pen", "points": [[25, 36], [82, 45]],
                 "erase": True, "size": 10, "dynamics": {"deposit": "even_opacity"}}
        r = editing("edit_document", erase)
        assert r["ok"] and r["result"]["can_undo"], r
        ok("undo_document", document_id=did, expected_revision=r["result"]["revision"])
        agent.stdin.close()
        assert agent.wait(timeout=10) == 0

    requests = [
        {"jsonrpc": "2.0", "id": 0, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}},
        {"jsonrpc": "2.0", "id": 1, "method": "tools/call",
         "params": {"name": "list_brush_presets", "arguments": {}}},
    ]
    mcp = subprocess.run([binary, "--mcp", directory], text=True, encoding="utf-8", capture_output=True, check=True,
        input="".join(json.dumps(request) + "\n" for request in requests), timeout=10)
    replies = [json.loads(line) for line in mcp.stdout.splitlines()]
    reply = next(line for line in replies if line.get("id") == 1)
    assert len(reply["result"]["structuredContent"]["presets"]) == 12, reply
