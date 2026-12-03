# Graphite Studio · Drawing tools

These are shared document edits, not editor-only shortcuts. Paint respects selection coverage, canvas crop, layer transforms and the active pixel or mask target. Applying one edit produces one undo step. The GSP format is unchanged.

## Desktop

On modest canvases these guides are overlaid on a [live composited preview](studio-paint-workflow.md), before the document is edited.

- **Lasso (L) → Fill selection**: draw a freehand outline or click a polygon, then use the command in the tool bar or **Edit → Fill selection** (`Ctrl+Backspace`). The foreground RGBA is composited into the selection; filling does not discard the selection. On an active mask, color luminance controls coverage.
- **Gradient (G)**: choose **Linear** or **Radial**, set the two color swatches, then drag in the canvas. The first point is the radial center; the second is the radius. Drag the handles to refine. The line/circle gives a geometry and color guide before painting. **Apply/Enter** commits; **Cancel/Esc** discards. If there's no selection, the gradient covers the visible canvas. The active raster or mask is the only target.
- **Brush path (P)**: drag out a start and end, then adjust the two cubic Bézier control handles on the canvas. The center line and outer guides show the curve and its approximate width. Use **Size** and **Taper…** before **Apply/Enter**. Start/end pressure tapers to full pressure in the middle, as allowed by the brush pressure settings; freehand smoothing does not alter the cubic. **Cancel/Esc** leaves no edit. The committed path is raster paint, not an editable vector object in GSP.

## JSONL / MCP

Discover these in `edit_document`, `preview_edit`, and the live editor's `propose_edit` schemas. Live edits still require desktop approval. All coordinates are source-canvas pixels and all color/pressure values are normalized to 0–1.

```json
[
  {"op":"selection.polygon","points":[[10,10],[80,20],[55,75]]},
  {"op":"selection.fill","target":"pixels","color":[0.76,0.48,0.26,1]},
  {"op":"paint.gradient","kind":"radial","target":"mask","start":[35,30],"end":[65,30],"start_color":[1,1,1,1],"end_color":[0,0,0,1]},
  {"op":"brush.path","target":"pixels","points":[[15,45],[30,12],[53,13],[75,48]],"size":4,"start_pressure":0.15,"end_pressure":0.3}
]
```

The mask example assumes the target layer already has a mask. Split the examples across independent edits if you do not want them to share one undo step. `brush.path` points are ordered as start, control 1, control 2, end. Color stops interpolate premultiplied RGBA, avoiding a color fringe when a stop is transparent.

## Acceptance

The offline document-only suite exercises exact fill coverage, linear and radial sampling, mask edits, cubic path taper, invalid inputs, and undo/redo. Linux BGFX OpenGL and Vulkan also exercise JSONL discovery, gradient mask pixels, preview rollback, and GSP save/reopen through the real agent. The Linux editor was checked interactively for lasso fill, gradient cancel/apply, radial mask editing, dragging both Bézier handles, undo/redo and saving the result. Native Windows and macOS were not rerun for these tools.
