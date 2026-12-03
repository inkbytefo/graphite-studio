# 4K paint preview and brush sampling

## Live preview

A draft stages one editable RGBA raster or its R8 mask rather than cloning the entire document. The unchanged layers and their existing GPU textures are reused. The committed document, export, undo and background I/O never see draft pixels. The final canvas still composites every necessary tile; this does not implement dirty-tile GPU rendering. Preview work is capped by pixels, pass count, scratch memory and brush work, and updates are coalesced while the handle moves. If a complex document exceeds any cap, the editor shows guides rather than doing an unbounded update.

## Measured on Linux

As an interactive test, `apps/editor/tests/PaintPreview4K.py` ran a masked gradient over three RGBA layers on a fixed 1440×900 Xvfb viewport. This measures input-to-visible-pixels with screen sampling, not GPU render time. Process RSS is not VRAM. Five steady updates were measured; these are local samples, not performance guarantees.

| Fixture | Build | First update | Median handle update | Additional process RSS |
| --- | --- | ---: | ---: | ---: |
| 3840×2160, three layers + mask | Previous `decb4d1` | Guides only | n/a | n/a |
| 3840×2160, three layers + mask | Target-raster preview | 557 ms | 453 ms | 75 MiB |
| 1920×1080, same structure | Previous `decb4d1` | 366 ms | 136 ms | 89 MiB |
| 1920×1080, same structure | Target-raster preview | 161 ms | 143 ms | 18 MiB |

These measurements used Vulkan/lavapipe software rendering. The 1080p steady median did not improve. Linux OpenGL and Vulkan tests matched all 33,177,600 UHD RGBA8 bytes between draft and Apply; the source and its undo state stayed unchanged. No RTX 3060, Windows, or macOS results were collected for this revision.

`graphite_paint_preview_parity --4k` is the standalone full-resolution check; set `GRAPHITE_BACKEND` explicitly before running. On Windows it is `graphite_paint_preview_parity.exe --4k` after a Release build with tests; it exercises the current backend, reports its draft/readback duration, and checks byte parity. Do not compare that number directly with the native input-to-display figures above.

## Smudge sampling

Use **Smudge (S) → Visible layers** to pick up the visible composite and write only to the selected raster. For separate retouching, create a blank layer above the art and paint into it. The visible crop is captured once at the start of the stroke, capped at 16 Mi-pixels, and released after the stroke. Masks retain their existing active-mask sampling; they cannot use visible-layer sampling.

JSONL/MCP operation: `{"op":"brush.smudge","sample":"visible_layers","points":[[18,30],[29,31],[44,29]],"size":18,"strength":0.55}`. The default is `active_layer`.

## Textured brush tips

In the latest editor, texture controls moved to [Brush Studio](brush-studio.md).

In **Brush… → Tip texture**, choose **Solid, Grain, or Dry brush**, or **Load tip image…**. For a custom image, black is full paint, white is no paint, and alpha attenuates coverage. Input must be a local supported raster image encoded in at most 8 MiB with neither side larger than 1024 px. The currently chosen tip is an editor setting, not part of GSP; the painted pixels are saved normally.

Use `tip_texture: "grain"` or `"dry"` on `brush.stroke` and `brush.path` in the agent. `tip_image` instead accepts a workspace-relative local path in the standalone agent. Custom paths are not accepted by live desktop sessions; their approved edits can use the built-in textures.
