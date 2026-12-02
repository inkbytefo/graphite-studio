import argparse
import base64
import json
from pathlib import Path
import subprocess
import tempfile


def run(binary, mode, workspace, requests):
    result = subprocess.run(
        [binary, mode, str(workspace)],
        input="\n".join(json.dumps(item) for item in requests) + "\n",
        text=True, encoding="utf-8", capture_output=True, check=True, timeout=30
    )
    return [json.loads(line) for line in result.stdout.splitlines()]


def request(tool, **kwargs):
    return {"tool": tool, "arguments": kwargs}


def test_cli(binary, workspace):
    first = {"document_id": 1, "expected_revision": 1}
    second = {"document_id": 1, "expected_revision": 2}
    third = {"document_id": 1, "expected_revision": 3}
    operations = [
        {"op": "layer.add", "kind": "levels"},
        {"op": "layer.update", "black_point": 0.1, "white_point": 0.9, "gamma": 1.25},
        {"op": "selection.rectangle", "x": 0, "y": 0, "width": 16, "height": 12},
        {"op": "mask.add"},
        {"op": "brush.stroke", "target": "mask", "points": [[8, 5]], "size": 3, "color": [0, 0, 0, 1]},
    ]
    new = request("new_document", name="Çalışma", width=32, height=20, background=[80, 110, 140, 255])
    responses = run(binary, "--jsonl", workspace, [
        new,
        request("edit_document", **first, operations=[
            {"op": "selection.rectangle", "x": 1, "y": 2, "width": 8, "height": 9},
            {"op": "layer.add", "kind": "raster"},
            {"op": "layer.update", "layer_id": 999, "opacity": 0.5},
        ]),
        request("inspect_document"),
        request("edit_document", **first, label="Masked Levels", operations=operations),
        request("edit_document", **first, operations=[{"op": "mask.invert"}]),
        request("undo_document", **second),
        request("redo_document", **third),
        request("save_document", document_id=1, expected_revision=4, path="document.gsp"),
        request("save_document", document_id=1, expected_revision=4, path="document.gsp"),
        request("export_image", document_id=1, expected_revision=4, path="../out.png"),
    ])
    assert responses[0]["ok"] and not responses[1]["ok"]
    assert "Operation 3" in responses[1]["error"]
    assert responses[2]["result"] == responses[0]["result"], "Failed batch changed the document"
    assert responses[3]["ok"] and responses[3]["result"]["history"] == ["New document", "Masked Levels"]
    assert responses[3]["result"]["target"] == "mask"
    assert not responses[4]["ok"] and "Revision conflict" in responses[4]["error"]
    assert len(responses[5]["result"]["layers"]) == 1 and responses[5]["result"]["can_redo"]
    assert responses[6]["result"]["layers"] == responses[3]["result"]["layers"]
    assert responses[7]["ok"] and not responses[7]["result"]["dirty"]
    assert not responses[8]["ok"] and not responses[9]["ok"]
    assert (workspace / "document.gsp").read_bytes()[:12] == b"GRAPHITE\x02\x00\x00\x00"
    return new


def test_layer_organization(binary, workspace):
    revision = {"document_id": 1, "expected_revision": 1}
    organize = [
        {"op": "layer.add", "kind": "raster", "name": "Ink"},
        {"op": "layer.add", "kind": "levels"},
        {"op": "layer.set_clipping", "layer_id": 3, "clipped": True},
        {"op": "layer.select_many", "layer_ids": [2, 3]},
        {"op": "layer.group", "name": "Ink and tone"},
        {"op": "layer.select_many", "layer_ids": [2, 3]},
    ]
    replies = run(binary, "--jsonl", workspace, [
        request("new_document", name="Layer stack", width=16, height=16),
        request("edit_document", **revision, operations=organize),
        request("edit_document", document_id=1, expected_revision=2, operations=[
            {"op": "layer.reparent", "layer_id": 2, "parent_id": 0},
            {"op": "layer.reparent", "layer_id": 4, "parent_id": 3},
        ]),
        request("inspect_document"),
        request("edit_document", document_id=1, expected_revision=2,
                operations=[{"op": "layer.ungroup", "layer_id": 4}]),
        request("undo_document", document_id=1, expected_revision=3),
    ])
    assert [r["ok"] for r in replies] == [True, True, False, True, True, True]
    grouped = replies[1]["result"]
    assert grouped == replies[3]["result"]
    assert grouped["selected_layer_ids"] == [2, 3]
    assert grouped["layers"][3]["kind"] == "group"
    assert grouped["layers"][1]["parent_id"] == grouped["layers"][2]["parent_id"] == 4
    assert grouped["layers"][2]["clipped"]
    assert len(replies[4]["result"]["layers"]) == 3
    assert replies[5]["result"]["layers"] == grouped["layers"]


def test_group_lifecycle(binary, workspace):
    def rev(n):
        return {"document_id": 1, "expected_revision": n}

    fixture = [
        {"op": "layer.add", "kind": "group", "name": "Destination"},
        {"op": "layer.add", "kind": "raster", "name": "Anchor"},
        {"op": "layer.select", "layer_id": 1},
        {"op": "layer.add", "kind": "group", "name": "Source"},
        {"op": "layer.add", "kind": "raster", "name": "Base"},
        {"op": "layer.add", "kind": "raster", "name": "Clip"},
        {"op": "layer.set_clipping", "layer_id": 6, "clipped": True},
        {"op": "mask.add", "layer_id": 4},
    ]
    replies = run(binary, "--jsonl", workspace, [
        request("new_document", name="Lifecycle", width=16, height=12),
        request("edit_document", **rev(1), operations=fixture),
        request("edit_document", **rev(2), operations=[{"op": "layer.duplicate", "layer_id": 4}]),
        request("edit_document", **rev(3), operations=[
            {"op": "layer.move_many", "layer_ids": [4, 7, 9], "target_id": 3, "placement": "above"},
        ]),
        request("edit_document", **rev(4), operations=[
            {"op": "layer.update", "layer_id": 9, "locked": True},
            {"op": "layer.delete", "layer_id": 7},
        ]),
        request("inspect_document"),
        request("edit_document", **rev(4), operations=[{"op": "layer.delete", "layer_id": 7}]),
        request("undo_document", **rev(5)),
    ])
    assert [r["ok"] for r in replies] == [True, True, True, True, False, True, True, True]
    assert "locked" in replies[4]["error"].lower()
    layout = replies[3]["result"]
    assert replies[5]["result"] == layout and len(layout["history"]) == 4
    assert [l["id"] for l in layout["layers"] if l["parent_id"] == 2] == [3, 4, 7]
    assert {(l["id"], l["parent_id"], l["has_mask"], l["clipped"]) for l in layout["layers"]} >= {
        (4, 2, True, False), (7, 2, True, False), (8, 7, False, False), (9, 7, False, True),
    }
    assert not {7, 8, 9} & {l["id"] for l in replies[6]["result"]["layers"]}
    assert replies[7]["result"]["layers"] == layout["layers"]


def test_group_render_actions(binary, workspace, gpu):
    rev = lambda n: {"document_id": 1, "expected_revision": n}
    setup = [
        {"op": "layer.add", "kind": "group", "name": "Masked group"},
        {"op": "layer.update", "opacity": 0.5},
        {"op": "layer.add", "kind": "raster", "name": "Ink"},
        {"op": "brush.stroke", "points": [[2.5, 2.5]], "size": 3, "color": [0, 0, 1, 1]},
        {"op": "mask.add", "layer_id": 2},
    ]
    req = [
        request("new_document", name="Groups", width=16, height=16),
        request("edit_document", **rev(1), operations=setup),
        request("edit_document", **rev(2), operations=[{"op": "layer.ungroup", "layer_id": 2}]),
        request("inspect_document"),
    ]
    if gpu:
        req.extend([
            request("sample_pixel", x=1, y=3),
            request("preview_edit", **rev(2), operations=[{"op": "layer.ungroup", "layer_id": 2, "discard_group_effects": True}]),
            request("inspect_document"),
            request("edit_document", **rev(2), operations=[{"op": "layer.rasterize_group", "layer_id": 2}]),
            request("sample_pixel", x=1, y=3),
            request("undo_document", **rev(3)),
            request("edit_document", **rev(4), operations=[{"op": "layer.ungroup", "layer_id": 2, "discard_group_effects": True}]),
            request("preview_document"),
        ])
    replies = run(binary, "--jsonl", workspace, req)
    assert [r["ok"] for r in replies] == [True, True, False, True] + ([True] * 8 if gpu else [])
    assert "preview and confirm" in replies[2]["error"].lower()
    assert replies[1]["result"] == replies[3]["result"], "Refusal mutates document"
    if gpu:
        assert replies[6]["result"] == replies[1]["result"], "Preview mutates document"
        original, raster = (replies[i]["result"]["rgba"] for i in (4, 8))
        assert max(abs(a - b) for a, b in zip(original, raster)) <= 1, (original, raster)
        assert replies[5]["result"]["image_base64"] == replies[11]["result"]["image_base64"]
        assert [l["kind"] for l in replies[7]["result"]["layers"]] == ["raster", "raster"]


def test_canvas_crop(binary, workspace):
    full = dict(x=0, y=0, width=12, height=10)
    crop = dict(x=2, y=1, width=8, height=6)
    rev = lambda n: {"document_id": 1, "expected_revision": n}
    replies = run(binary, "--jsonl", workspace, [
        request("new_document", name="Crop", width=12, height=10),
        request("edit_document", **rev(1), operations=[
            {"op": "document.crop_canvas", **crop}, {"op": "document.crop_canvas", **dict(crop, x=11)},
        ]),
        request("inspect_document"),
        request("edit_document", **rev(1), operations=[{"op": "document.crop_canvas", **crop}]),
        request("save_document", **rev(2), path="crop.gsp"),
        request("edit_document", **rev(2), operations=[{"op": "document.reset_canvas_crop"}]),
        request("undo_document", **rev(3)),
    ])
    assert [r["ok"] for r in replies] == [True, False, True, True, True, True, True]
    assert replies[2]["result"] == replies[0]["result"] and replies[2]["result"]["canvas_bounds"] == full
    assert replies[3]["result"]["canvas_bounds"] == crop
    assert replies[5]["result"]["canvas_bounds"] == full and replies[6]["result"]["canvas_bounds"] == crop
    assert (workspace / "crop.gsp").read_bytes()[:12] == b"GRAPHITE\x06\x00\x00\x00"
    reopened, = run(binary, "--jsonl", workspace, [request("open_document", path="crop.gsp")])
    assert reopened["ok"] and reopened["result"]["canvas_bounds"] == crop


def test_selection_composition(binary, workspace):
    rev = lambda n: {"document_id": 1, "expected_revision": n}
    def shape(op, x, y, w, h, mode="replace"):
        return {"op": f"selection.{op}", "x": x, "y": y, "width": w, "height": h, "mode": mode}
    replies = run(binary, "--jsonl", workspace, [
        request("new_document", name="Selection", width=12, height=10),
        request("edit_document", **rev(1), operations=[
            shape("rectangle", 3, 3, 3, 3), shape("ellipse", 4, 3, 5, 5, "add")]),
        request("edit_document", **rev(2), operations=[shape("rectangle", 3, 3, 3, 3, "invalid")]),
        request("inspect_document"),
        request("edit_document", **rev(2), operations=[
            shape("rectangle", 4, 3, 3, 3, "intersect"), {"op": "selection.expand", "radius": 1},
            {"op": "selection.contract", "radius": 1}, {"op": "selection.feather", "radius": 1},
            {"op": "selection.invert"}, {"op": "mask.add"},
        ]),
    ])
    assert [r["ok"] for r in replies] == [True, True, False, True, True]
    assert replies[3]["result"] == replies[1]["result"]
    assert replies[1]["result"]["selection"] == dict(x=3, y=3, width=6, height=5)
    assert replies[1]["result"]["selection_has_coverage"]
    assert replies[4]["result"]["selection"] == dict(x=0, y=0, width=12, height=10)
    assert replies[4]["result"]["layers"][0]["has_mask"]


def test_affine(binary, workspace, gpu):
    rev = lambda n: {"document_id": 1, "expected_revision": n}
    xform = {"op": "layer.transform", "layer_id": 1, "x": 5, "rotation": 90}
    operations = [
        xform,
        {"op": "brush.stroke", "points": [[2.5, 1.5]], "size": 1, "color": [1, 0, 0, 1]},
    ]
    new = request("new_document", name="Affine", width=8, height=6, background=[0, 0, 0, 0])
    replies = run(binary, "--jsonl", workspace, [
        new,
        request("edit_document", **rev(1), operations=[{"op": "layer.transform", "scale_x": 0}]),
        request("inspect_document"),
        request("edit_document", **rev(1), operations=operations),
        request("save_document", **rev(2), path="affine.gsp"),
        request("undo_document", **rev(2)),
        *([request("redo_document", **rev(3)), request("sample_pixel", x=2, y=1)] if gpu else []),
    ])
    assert [r["ok"] for r in replies[:6]] == [True, False, True, True, True, True]
    assert replies[2]["result"] == replies[0]["result"]
    p = replies[3]["result"]["layers"][0]
    assert p["x"] == 5 and p["rotation"] == 90 and p["scale_x"] == 1
    assert replies[5]["result"]["layers"][0]["rotation"] == 0
    assert (workspace / "affine.gsp").read_bytes()[:12] == b"GRAPHITE\x07\x00\x00\x00"
    if gpu:
        assert replies[-1]["result"]["rgba"] == [255, 0, 0, 255]
        preview = run(binary, "--jsonl", workspace, [
            new, request("preview_edit", **rev(1), operations=operations), request("inspect_document")])
        assert preview[1]["ok"] and preview[2]["result"] == preview[0]["result"]


def test_brush_pressure(binary, workspace, gpu):
    new = request("new_document", name="Pressure", width=32, height=22, background=[0, 0, 0, 0])
    refs = {"document_id": 1, "expected_revision": 1}
    brush = {"op": "brush.stroke", "points": [[6.5, 6.5, 0.25]], "size": 8, "hardness": 1, "color": [1, 0, 0, 1]}
    mouse = dict(brush, points=[[20.5, 6.5]])
    square = dict(brush, points=[[17.5, 17.5, 0.1]], size=6, tip="square", flow=0.5,
                  pressure_size=False, pressure_opacity=False, spacing=0.35, smoothing=0.25)
    bad_points = ([-0.1, 0, 1], [1, 1, 1.1], [1, 1, 0.5, 0.5], [1, 1, "half"])
    replies = run(binary, "--jsonl", workspace, [
        new,
        *[request("edit_document", **refs, operations=[dict(brush, points=[point])]) for point in bad_points],
        request("inspect_document"),
        request("edit_document", **refs, operations=[brush, mouse, square]),
        *([request("sample_pixel", x=6, y=6), request("sample_pixel", x=8, y=6),
           request("sample_pixel", x=20, y=6), request("sample_pixel", x=19, y=19)] if gpu else []),
    ])
    assert all(not r["ok"] for r in replies[1:5])
    assert replies[5]["result"] == replies[0]["result"]
    assert replies[6]["ok"], replies[6]
    if gpu:
        assert [r["result"]["rgba"][3] for r in replies[-4:]] == [63, 0, 255, 127]

    methods = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2024-11-05",
         "capabilities": {}, "clientInfo": {"name": "pressure-replay", "version": "1"}}},
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
    ]
    def call(i, tool, **args):
        return {"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": {"name": tool, "arguments": args}}
    methods += [call(3, "new_document", **new["arguments"]), call(4, "edit_document", **refs, operations=[brush])]
    if gpu:
        methods += [call(5, "sample_pixel", x=6, y=6)]
    responses = {r["id"]: r["result"] for r in run(binary, "--mcp", workspace, methods)}
    edit = next(t for t in responses[2]["tools"] if t["name"] == "edit_document")
    operation = next(op for op in edit["inputSchema"]["properties"]["operations"]["items"]["oneOf"]
                     if op["properties"]["op"].get("const") == "brush.stroke")
    fields = operation["properties"]
    assert {"flow", "spacing", "smoothing", "tip", "pressure_size", "pressure_opacity"} <= fields.keys()
    assert fields["points"]["items"]["maxItems"] == 3
    assert not responses[4].get("isError"), responses[4]
    if gpu:
        assert responses[5]["structuredContent"]["rgba"][3] == 63


def test_mcp(binary, workspace, new, gpu):
    operations = [
        {"op": "layer.add", "kind": "brightness_contrast"},
        {"op": "layer.update", "brightness": -0.25},
        {"op": "selection.rectangle", "x": 0, "y": 0, "width": 16, "height": 12},
        {"op": "mask.add"},
    ]
    def rpc(id, method, params=None):
        return {"jsonrpc": "2.0", "id": id, "method": method, "params": params or {}}

    def tool(id, operation_name, **args):
        return rpc(id, "tools/call", {"name": operation_name, "arguments": args})

    rev = {"document_id": 1, "expected_revision": 1}
    requests = [
        rpc(1, "initialize", {"protocolVersion": "2025-11-25", "capabilities": {}}),
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        rpc(2, "tools/list"),
        tool(3, "new_document", **new["arguments"]),
    ]
    if gpu:
        requests.extend([
            tool(4, "preview_edit", **rev, operations=operations),
            tool(5, "inspect_document"),
            tool(6, "edit_document", **rev, operations=operations),
            tool(7, "preview_document"),
            tool(8, "export_image", document_id=1, expected_revision=2, path="out.png"),
            tool(9, "export_image", document_id=1, expected_revision=2, path="out.png"),
            tool(10, "open_document", path="document.gsp"),
            tool(11, "close_document", document_id=1, expected_revision=2, discard=True),
            tool(12, "open_document", path="document.gsp"),
            tool(13, "preview_document"),
            tool(14, "sample_pixel", x=20, y=15),
        ])
    responses = {item["id"]: item["result"] for item in run(binary, "--mcp", workspace, requests)}
    assert responses[1]["protocolVersion"] == "2025-11-25"
    tools = {entry["name"]: entry for entry in responses[2]["tools"]}
    schema_operations = tools["edit_document"]["inputSchema"]["properties"]["operations"]["items"]["oneOf"]
    names = {operation["properties"]["op"]["const"] for operation in schema_operations}
    assert {"layer.select_many", "layer.group", "layer.ungroup", "layer.reparent", "layer.set_clipping",
        "document.crop_canvas", "document.reset_canvas_crop", "layer.transform", "layer.apply_tone_preset"} <= names
    assert {"selection.ellipse", "selection.invert", "selection.expand", "selection.contract"} <= names
    assert responses[3]["structuredContent"]["revision"] == 1
    if not gpu:
        return
    assert responses[4]["structuredContent"]["draft"]
    assert responses[5]["structuredContent"] == responses[3]["structuredContent"], "Preview changed document"
    assert responses[6]["structuredContent"]["revision"] == 2
    proposed = base64.b64decode(responses[4]["content"][1]["data"])
    final = base64.b64decode(responses[7]["content"][1]["data"])
    exported = (workspace / "out.png").read_bytes()
    assert exported[37:41] == b"pHYs"
    assert proposed == final == exported[:33] + exported[54:]
    assert responses[9]["isError"] and responses[10]["isError"]
    assert responses[12]["structuredContent"]["layers"][-1]["kind"] == "levels"
    assert base64.b64decode(responses[13]["content"][1]["data"]) != final
    assert responses[14]["structuredContent"]["rgba"] == [80, 110, 140, 255]

    cli = run(binary, "--jsonl", workspace, [
        new,
        request("edit_document", **rev, operations=operations),
        request("preview_document"),
    ])
    assert base64.b64decode(cli[2]["result"]["image_base64"]) == final


def test_color_tone(binary, workspace, gpu):
    rev1 = {"document_id": 1, "expected_revision": 1}
    rev2 = {"document_id": 1, "expected_revision": 2}
    inverted_red = [[0, 1], [1, 0]]
    requests = [
        request("new_document", name="Tone", width=8, height=4, background=[255, 0, 0, 255]),
        request("edit_document", **rev1, operations=[
            {"op": "layer.add", "kind": "curves"},
            {"op": "layer.update", "curve_channels": {"red": inverted_red}},
            {"op": "layer.add", "kind": "hue_saturation"},
            {"op": "layer.apply_tone_preset", "preset": "vivid"},
            {"op": "layer.update", "saturation": 0.5, "hue": 120},
        ]),
        request("edit_document", **rev2, operations=[
            {"op": "layer.update", "hue": 181},
        ]),
        request("save_document", **rev2, path="tone.gsp"),
    ]
    if gpu:
        requests.append(request("inspect_histogram"))
    responses = run(binary, "--jsonl", workspace, requests)
    assert responses[1]["ok"], responses[1]
    red = responses[1]["result"]["layers"][1]
    hue = responses[1]["result"]["layers"][2]
    assert red["curve_points"] == [[0, 0], [1, 1]] and red["curve_channels"]["red"] == inverted_red
    assert hue["hue"] == 120 and hue["saturation"] == 0.5
    assert "desaturate" in hue["tone_presets"]
    assert not responses[2]["ok"] and responses[3]["ok"]
    restored = run(binary, "--jsonl", workspace, [request("open_document", path="tone.gsp")])
    assert restored[0]["ok"] and restored[0]["result"]["layers"] == responses[1]["result"]["layers"]
    if gpu:
        bins = responses[4]["result"]
        assert all(channel[0] == 32 and sum(channel) == 32
                   for channel in [bins["bins"], bins["red"], bins["green"], bins["blue"]])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--gpu", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="graphite-agent-") as directory:
        workspace = Path(directory)
        new = test_cli(args.binary, workspace)
        test_layer_organization(args.binary, workspace)
        test_group_lifecycle(args.binary, workspace)
        test_group_render_actions(args.binary, workspace, args.gpu)
        test_canvas_crop(args.binary, workspace)
        test_affine(args.binary, workspace, args.gpu)
        test_selection_composition(args.binary, workspace)
        test_color_tone(args.binary, workspace, args.gpu)
        test_brush_pressure(args.binary, workspace, args.gpu)
        test_mcp(args.binary, workspace, new, args.gpu)
