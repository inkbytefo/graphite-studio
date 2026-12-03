"""Exercise the new paints via the standalone JSONL entry point."""
import json
import pathlib
import struct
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
        assert {"selection.fill", "paint.gradient", "brush.path", "brush.smudge"} <= offered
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
        doc = ok("new_document", name="Smudge tools", width=48, height=36, background=[28, 36, 64, 255])
        did = doc["document_id"]
        doc = edit(doc["revision"],
            {"op": "selection.rectangle", "x": 0, "y": 0, "width": 22, "height": 36},
            {"op": "selection.fill", "color": [1, .25, 0, 1]},
            {"op": "selection.clear"})
        smudge = {"op": "brush.smudge", "points": [[16, 18], [20, 18], [25, 18], [29, 18]],
                  "size": 16, "hardness": .85, "strength": .95, "pressure_size": False}
        red = [255, 63, 0, 255]
        blue = [28, 36, 64, 255]
        if gpu:
            assert sample(17, 18) == red and sample(26, 18) == blue
        initial = ok("inspect_document")
        result = request("edit_document", document_id=did, expected_revision=doc["revision"],
            operations=[dict(smudge, color=[0, 1, 0, 1])])
        assert not result["ok"] and ok("inspect_document") == initial
        doc = edit(doc["revision"], smudge)
        assert doc["history_index"] == initial["history_index"] + 1
        if gpu:
            dragged = sample(25, 18)
            assert dragged[0] > blue[0] and dragged[3] == 255 and sample(26, 0) == blue, dragged
        doc = ok("undo_document", document_id=did, expected_revision=doc["revision"])
        if gpu:
            assert sample(25, 18) == blue
        doc = ok("redo_document", document_id=did, expected_revision=doc["revision"])
        if gpu:
            assert sample(25, 18) == dragged
        ok("close_document", document_id=did, expected_revision=doc["revision"], discard=True)

        # Custom grayscale tip: black left half deposits; white right half leaves a gap.
        row = b"\0" * 24 + b"\xff" * 24
        body = row * 16
        bmp = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54)
        bmp += struct.pack("<IiiHHIIiiII", 40, 16, 16, 1, 24, 0, len(body), 0, 0, 0, 0)
        pathlib.Path(directory, "two-tone-tip.bmp").write_bytes(bmp + body)
        doc = ok("new_document", name="Custom tips", width=48, height=36, background=[0, 0, 0, 0])
        did = doc["document_id"]
        tip = {"op": "brush.stroke", "size": 20, "hardness": 1, "points": [[24, 18]],
               "color": [1, 0.3, 0.1, 1], "tip_image": "two-tone-tip.bmp"}
        invalid = request("edit_document", document_id=did, expected_revision=doc["revision"],
                          operations=[dict(tip, tip_image="../two-tone-tip.bmp")])
        assert not invalid["ok"] and ok("inspect_document") == doc
        doc = edit(doc["revision"], tip)
        if gpu:
            assert sample(20, 18)[3] > 240 and sample(29, 18)[3] == 0
        dry_path = dict(path, points=[[6, 26], [13, 29], [30, 23], [39, 28]], tip_texture="dry")
        doc = edit(doc["revision"], dry_path)
        if gpu:
            assert sample(20, 26)[3] > 0
        ok("close_document", document_id=did, expected_revision=doc["revision"], discard=True)

        if gpu:
            doc = ok("new_document", name="Merged smudge", width=48, height=36, background=[28, 36, 64, 255])
            did = doc["document_id"]
            doc = edit(doc["revision"],
                {"op": "selection.rectangle", "x": 0, "y": 0, "width": 22, "height": 36},
                {"op": "selection.fill", "color": [1, .25, 0, 1]}, {"op": "selection.clear"},
                {"op": "layer.add", "kind": "raster", "name": "Retouch"})
            assert sample(25, 18) == blue
            doc = edit(doc["revision"], dict(smudge, sample="visible_layers"))
            dragged = sample(25, 18)
            assert dragged[0] > blue[0] and sample(26, 0) == blue
            retouch_id = doc["selected_layer_id"]
            doc = edit(doc["revision"], {"op": "layer.update", "layer_id": retouch_id, "visible": False})
            assert sample(25, 18) == blue, "merged retouch must not write to the sampled layers"
            doc = edit(doc["revision"], {"op": "layer.update", "layer_id": retouch_id, "visible": True}, {"op": "mask.add"})
            r = request("edit_document", document_id=did, expected_revision=doc["revision"], operations=[
                dict(smudge, sample="visible_layers", target="mask")])
            assert not r["ok"] and ok("inspect_document") == doc
        agent.stdin.close()
        assert agent.wait(timeout=10) == 0
