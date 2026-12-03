"""Exercise the new paints via the standalone JSONL entry point."""
import json
import pathlib
import subprocess
import sys
import tempfile

gpu = "--gpu" in sys.argv[2:]
with tempfile.TemporaryDirectory() as directory:
    with subprocess.Popen([sys.argv[1], "--jsonl", directory], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as agent:
        def request(tool, **arguments):
            agent.stdin.write(json.dumps({"tool": tool, "arguments": arguments}) + "\n")
            agent.stdin.flush()
            return json.loads(agent.stdout.readline())

        def ok(tool, **arguments):
            r = request(tool, **arguments)
            assert r["ok"], r
            return r["result"]

        tools = ok("list_tools")["tools"]
        schema = next(t["inputSchema"] for t in tools if t["name"] == "edit_document")
        offered = {o["properties"]["op"]["const"] for o in schema["properties"]["operations"]["items"]["oneOf"]}
        assert {"selection.fill", "paint.gradient", "brush.path"} <= offered
        sample = lambda x, y: ok("sample_pixel", x=x, y=y)["rgba"]

        doc = ok("new_document", name="Paint tools", width=48, height=36, background=[0, 0, 0, 0])
        did = doc["document_id"]

        def edit(rev, *operations):
            return ok("edit_document", document_id=did, expected_revision=rev, operations=operations)

        polygon = {"op": "selection.polygon", "points": [[3, 3], [38, 6], [34, 29], [8, 27]]}
        fill = {"op": "selection.fill", "color": [0.8, 0.2, 0.1, 1], "target": "pixels"}
        doc = edit(doc["revision"], polygon, fill)
        assert doc["can_undo"] and doc["selection"]
        if gpu:
            assert sample(19, 15) == [204, 51, 25, 255]
            assert sample(45, 35)[3] == 0
        gradient = {"op": "paint.gradient", "kind": "radial", "start": [19, 15], "end": [36, 15],
                    "start_color": [1, 1, 1, 1], "end_color": [0, 0, 0, 1], "target": "mask"}
        doc = edit(doc["revision"], {"op": "mask.add"}, gradient)
        assert doc["target"] == "mask" and doc["layers"][0]["has_mask"]
        if gpu:
            center, outside = sample(19, 15), sample(36, 15)
            assert center[3] > 235 and outside[3] == 0, (center, outside)
        path = {"op": "brush.path", "points": [[6, 18], [8, 4], [32, 29], [39, 17]],
                "start_pressure": 0.2, "end_pressure": 0.3, "target": "pixels",
                "size": 6, "color": [0.7, 0.9, 0.2, 1], "flow": 0.9, "tip": "round"}
        rev = doc["revision"]
        bad = dict(gradient, end=gradient["start"])
        result = request("edit_document", document_id=did, expected_revision=rev,
                         operations=[{"op": "layer.add", "kind": "raster"}, bad])
        assert not result["ok"] and result["error_code"] == "invalid_edit" and result["operation_index"] == 2, result
        before = ok("inspect_document")
        assert before["revision"] == rev and len(before["layers"]) == 1
        if gpu:
            assert ok("preview_edit", document_id=did, expected_revision=rev, operations=[path])["draft"]
            assert ok("inspect_document") == before
        doc = edit(rev, path)
        doc = ok("undo_document", document_id=did, expected_revision=doc["revision"])
        assert doc["can_redo"]
        doc = ok("redo_document", document_id=did, expected_revision=doc["revision"])
        assert not doc["can_redo"]
        ok("save_document", document_id=did, expected_revision=doc["revision"], path="paint.gsp")
        assert pathlib.Path(directory, "paint.gsp").is_file()
        opened = ok("open_document", path="paint.gsp")
        assert len(opened["layers"]) == 1 and opened["layers"][0]["has_mask"]
        agent.stdin.close()
        assert agent.wait(timeout=10) == 0
