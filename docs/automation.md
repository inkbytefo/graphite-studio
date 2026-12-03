# CLI, MCP and desktop automation

`graphite-agent` is a line-oriented stdio program. It does not start a network server. On Windows, use `graphite-agent.exe` and `GraphiteStudio.exe`. See [Build and testing](build-and-testing.md) for target configuration and dependencies.

| Mode | Invocation | Document and write access |
| --- | --- | --- |
| Standalone JSONL | `graphite-agent --jsonl WORKSPACE` | Owns one document. Opens, edits, saves and exports inside an existing workspace directory. |
| Standalone MCP | `graphite-agent --mcp WORKSPACE` | Same standalone tools via MCP JSON-RPC over stdio. |
| Live JSONL | `graphite-agent --jsonl-live SESSION` | Reads the active document and proposes edits; only the desktop user can apply them. |
| Live MCP | `graphite-agent --mcp-live SESSION` | Same live tools via MCP JSON-RPC over stdio. |

`WORKSPACE` is a filesystem directory, not the desktop panel layout. Each request is one UTF-8 JSON line terminated by a newline. Keep the process open between dependent requests, read one response at a time, and keep application diagnostics separate from stdout. Requests larger than 1 MiB are rejected.

## Discover the contract

- JSONL: send `{"tool":"list_tools","arguments":{}}`. Normal requests use the same `tool` / `arguments` fields. Success is `{"ok":true,"result":{...}}`; failure is `{"ok":false,"error_code":"…","error":"…"}`, with a one-based `operation_index` for an invalid edit within a batch.
- MCP: call `initialize`, then `tools/list` and `tools/call`. Tool arguments go under `params.arguments`, with the tool name in `params.name`. Inspect `result.isError` and `result.structuredContent` for tool outcomes. Invalid RPC envelopes and methods instead return a top-level JSON-RPC `error`. Preview images are returned as an `image/png` content item in MCP and as the `image_base64` field of a JSONL result.
- `get_editor_contract` reports Graphite's editor contract independently of the MCP protocol version. It can be called without an open document, as can `list_brush_presets`.
- To configure an MCP client, set its stdio command to the executable path and its argument list to `["--mcp", "/absolute/path/to/workspace"]`. Use `--mcp-live` and the desktop session path for live workflows.

Minimal MCP discovery from a POSIX shell, using a freshly initialized process:

```sh
mkdir -p agent-work
./build/release/graphite-agent --mcp agent-work <<'JSONL'
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"demo","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"get_editor_contract","arguments":{}}}
JSONL
```

Replace the executable path with your build output path. The server negotiates `2025-06-18` if specifically requested, and otherwise replies with `2025-11-25` to a nonempty version request.

## Create, edit and save a project

From the repository root, run this Python 3 example from a fresh shell. Set `GRAPHITE_AGENT` if your executable is not under `build/release`. It does not need a graphics device: a brush edit and a layered save use the CPU document library.

```python
import json, os, subprocess, tempfile
from pathlib import Path

exe = Path(os.environ.get("GRAPHITE_AGENT", "build/release/graphite-agent")).resolve()
root = Path(tempfile.mkdtemp(prefix="graphite-demo-"))
with subprocess.Popen([str(exe), "--jsonl", str(root)], stdin=subprocess.PIPE,
                      stdout=subprocess.PIPE, text=True, encoding="utf-8") as agent:
    def call(tool, **arguments):
        agent.stdin.write(json.dumps({"tool": tool, "arguments": arguments}) + "\n")
        agent.stdin.flush()
        line = agent.stdout.readline()
        if not line:
            raise RuntimeError("Graphite agent closed stdout")
        reply = json.loads(line)
        if not reply["ok"]:
            raise RuntimeError(reply)
        return reply["result"]

    doc = call("new_document", name="Ink study", width=192, height=128,
               background=[246, 242, 232, 255])
    doc = call("edit_document", document_id=doc["document_id"],
               expected_revision=doc["revision"], label="Ink study", operations=[
        {"op": "layer.add", "kind": "raster", "name": "Ink"},
        {"op": "brush.stroke", "preset": "pressure-ink", "size": 14,
         "color": [0.12, 0.16, 0.24, 1],
         "points": [[18, 84, .35], [68, 40, .75], [122, 62, 1], [168, 30, .5]]}
    ])
    saved = call("save_document", document_id=doc["document_id"],
                 expected_revision=doc["revision"], path="ink-study.gsp")
    print(root / saved["path"])
    agent.stdin.close()
    if agent.wait() != 0:
        raise RuntimeError("Graphite agent failed")
```

## Coordinates, revisions and output

- Document IDs belong to one agent session; layer IDs belong to one document. Use the `document_id` and `revision` returned by `new_document`, `open_document` or `inspect_document`. Pass the latter as `expected_revision` on edits, previews of edits, undo/redo and file output. After `revision_conflict`, inspect again and re-evaluate the operation rather than blindly replaying it.
- Positions are in source-canvas pixels from the top left, with X right and Y down. Cropping changes the visible `canvas_bounds`, not source coordinates; layer transform pivots are layer-local. Inspect reports layers bottom to top. A new layer becomes selected; operations that accept an omitted `layer_id` use the active layer. The crop can affect the preview, histogram and export.
- An edit accepts 1–64 ordered operations as an atomic batch and contributes one reversible history entry when applied. Operations cover crop/resolution, layer and group structure, clipping and masks, selection and fill, tone adjustments, transforms, linear/radial gradients and brush operations. Use the advertised schema for per-operation fields and constraints. `preview_edit` renders a draft then rolls back, leaving the document revision untouched; committing still requires `edit_document`.
- `brush.stroke` supports optional pressure on each point and erasing with `erase: true`. `brush.path` takes four cubic Bézier points. `brush.smudge` can sample the active layer or visible layers, but visible-layer sampling is not available on masks. Paint colors in operation arguments are normalized RGBA, while `new_document.background` and `sample_pixel.rgba` use bytes. Preset IDs come from `list_brush_presets`; standalone clients may also use a workspace-relative `preset_file` (`.gbrush`) or permitted tip/grain image paths.
- File arguments are workspace-relative. Canonical resolution rejects targets outside the workspace, including symlink resolutions that leave it. Input must be an existing regular file, and output requires an existing parent and a regular destination if one exists. Existing outputs require `overwrite: true`. Unsaved edits prevent replacing the standalone document; `close_document` needs `discard: true` to discard dirty state.
- `save_document` writes a layered `.gsp`; `export_image` writes a flattened PNG, JPEG, BMP or TGA. Preview, composite sampling and export require a usable BGFX backend; if initialization without a window fails, the standalone agent attempts a hidden GLFW window. These operations are not guaranteed on an arbitrary headless host. `preview_document.max_side` defaults to 512 and accepts 64–768.

### Asynchronous standalone output

1. Call `start_output_job` with `kind` (`save` or `export`), `path`, `document_id`, `expected_revision` and optional `overwrite`. The response gives a `job_id` and `source_revision`. The job initially reports `queued`; export may already have staged a GPU readback, but the first status poll starts advancing work toward a write.
2. Poll `output_job_status` with that ID until `completed`, `cancelled` or `failed`. During work the response exposes `progress_percent` and a phase such as `reading_pixels`, `working` or `publishing`. Indicate success only after `completed`. A failed job status carries its own error fields even when the status call succeeds.
3. `cancel_output_job` can stop work before publication, not undo a published file. Keep the agent running and poll to a terminal result; exiting asks the worker to cancel outstanding prepublication work. Only one output job can be active; a new job replaces the last retained job record.

A save or export uses the revision captured when the job was submitted. Edits can continue, but a save of an older revision does not mark newer edits clean. Synchronous output is blocked while an asynchronous job is active.

## Desktop review mode

Run the desktop with a **new, not pre-created** session directory under an existing parent; connect the agent to that same directory after the application launches:

```sh
# Terminal 1 (with display); the desktop creates this unused session directory.
./build/release/GraphiteStudio --agent-session ./graphite-review
# Terminal 2, after opening a project in the desktop:
./build/release/graphite-agent --jsonl-live ./graphite-review
```

Use a local, private directory and only connect trusted clients. The live transport uses a scoped session marker and local files, not remote authentication. Follow this flow:

1. Call `inspect_document` for the active document ID, revision and layer state; call `preview_document` as needed. Live inspection omits the document's filesystem path.
2. Submit `propose_edit` with the same edit-batch arguments as standalone `edit_document`. Only one proposal may wait for review. Graphite opens **Agent review** with before/after images generated from a rolled-back draft.
3. The person at the editor chooses **Approve** or **Decline**. A changed document, tab, selection or edit target can invalidate the proposal; dismiss it and inspect again. Applying a valid proposal makes one history entry and can be undone from the desktop.
4. Poll `proposal_status` with the returned `proposal_id`. Outcomes include `pending`, `stale`, `declined`, `applied` and `failed`; only a bounded set of recent decisions is retained. If a reply is lost, inspect or check the known proposal before submitting again.

Live mode does not expose opening, saving, export, output jobs, direct edits or arbitrary disk-backed brush assets. Desktop save/export remains a separate user action.


## Vector operations

Create a layer with `{"op":"layer.add","kind":"vector"}`, then set its editable geometry with `{"op":"vector.replace","svg":"<svg>…</svg>"}`. Omit `layer_id` to use the selected vector layer. A malformed or unsupported SVG rejects the whole edit batch. `open_document` supports editable SVG and `export_vector_svg` saves the active vector layer (same path/revision/overwrite fields as `export_image`). `inspect_document` reports `vector_shapes` for vector layers. The supported subset and limits are in [Files and recovery](files.md); it is not a general SVG renderer.
