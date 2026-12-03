# Painting workflow additions

The existing GSP format is unchanged. Document edits still use the same CPU painting code from the editor and the agent.

- **Live paint preview:** Gradient and Brush path show the real composited result on the canvas while you drag their handles. The preview is temporary: use **Apply/Enter** to commit or **Escape/Cancel** to discard. The temporary image never changes saved projects, exported pixels, or agent state. Large canvases or costly strokes show a guides-only message; applying still uses the full document operation.
- **Smudge (S):** Size and strength control how much existing paint is carried along a stroke. The tool does not deposit the foreground color; click alone does not redraw. It edits the active raster or mask, obeys the selection and crop, and the stroke is one undo step.
- **Workspace → Reference panel:** Open a local image with the panel’s **Open image** button, then zoom or pan it independently of the document. The reference is an editor-only helper. It is not a layer, isn't written into GSP, and never appears in exports. Remove it with **Clear**.

## Agent example

As an item in the `edit_document` operation list:

```json
{"op":"brush.smudge","target":"pixels","points":[[18,30],[29,31],[44,29]],"size":18,"strength":0.55}
```

Like `brush.stroke`, the optional third value in a point is pressure in 0–1. `brush.smudge` accepts neither `color` nor `erase`. Live agent proposals still require approval. The desktop reference panel is deliberately not an agent or document operation.

## Verification

Linux BGFX OpenGL/Vulkan Release: 22/22 tests, including JSONL smudge coverage and undo/redo. The offline document-only suite: 8/8. The native Linux editor showed the committed gradient pixels during the draft (checked outside the guide overlay), discarded gradient and path drafts, and restored pixels with a single Undo. A reference image was loaded through the real panel; PNG exports before and after loading it were byte-identical. Windows and macOS were not rerun for these additions.

For a reproducible native X11 preview check, see [PaintDraftSmoke.py](../apps/editor/tests/PaintDraftSmoke.py).
