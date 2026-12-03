# Brush Studio v1

Graphite uses one CPU stroke engine for Paint, Eraser, Smudge, editable cubic paths and the agent. There is no separate legacy brush engine. The project codec has not been changed: `.gsp` saves painted pixels and masks, not a dependency on a brush file. The `.gbrush` codec is separate.

## In the desktop editor

Open **Workspace → Brush Studio** or press **Shift+B**. The canvas toolbar also has **Studio…**. The library shows genuine brush strokes rendered by the same engine. Filter by family, mark favourites, duplicate into the local library, reset to a saved recipe, or import/export a `.gbrush`. **Use brush** applies the draft to the main tools and switches to the appropriate Paint, Eraser or Smudge mode. The separate **Test Pad** has a pressure slider and never changes the current document.

The factory library contains twelve original presets:

| Family | Presets |
| --- | --- |
| Ink | Fine Liner, Technical Pen, Pressure Ink |
| Shading | Pepper Shader, Whip Shader, Soft Airbrush |
| Texture | Graphite HB, Charcoal, Dry Bristle |
| Blend | Soft Blender, Texture Blender, Visible-Layer Blend |

**Stamp** follows each dab and can rotate with the stroke. **Grain** is a separate repeating texture anchored to canvas coordinates. Tip and grain can use built-in textures or import your own grayscale image; black means full coverage, white means none, and transparency reduces coverage. Shape, pressure response, spacing, stabilization, taper and seeded jitter are separate settings. Pressure curves are independent for size, opacity and flow.

**Build-up** deposits at every dab; **Even opacity** limits overlapping dabs to the strongest coverage against the original raster, so overlapping stamps do not continually darken the stroke. Eraser and mask painting use the same coverage rules. Smudge moves existing pigment and has its own transport behavior rather than Even opacity. Visible-layer sampling still writes only to the selected raster. End taper is resolved on release from the original raster snapshot; exceptionally long inputs retain the provisional stroke if the bounded dab replay limit is exceeded.

## Agent

`list_brush_presets` works before a document is opened, in JSONL/MCP and in the live desktop connection. Select one by ID with `preset`; fields you supply override that definition. A standalone workspace can use `preset_file` for a workspace-relative `.gbrush`; that option is intentionally unavailable in a live session.

```json
{"op":"brush.stroke","preset":"pepper-shader","points":[[18,30,0.4],[29,31,0.8],[44,29,0.7]],"dynamics":{"seed":118,"jitter_size":0.42}}
{"op":"brush.stroke","preset":"fine-liner","erase":true,"points":[[18,30],[44,29]],"dynamics":{"deposit":"even_opacity"}}
{"op":"brush.smudge","preset":"visible-layer-blend","points":[[18,30],[29,31],[44,29]]}
```

The shared schema exposes four response values for each pressure curve at inputs 0, ⅓, ⅔ and 1. For custom assets, standalone agents can use `tip_image` and `grain_image` with workspace-relative paths, or choose built-in textures in either mode. Live mutations still require desktop approval.

`.gbrush` v1 is a bounded local file, not a plug-in: little-endian versioned recipe, at most two embedded R8 assets up to 1024×1024, roughly 2 MiB plus metadata, and no executable content or runtime smudge snapshot. Output files are staged atomically, and existing exports are never overwritten without an explicit replacement path.

## Scope

No Procreate/ArmorPaint proprietary brush format support, node graph UI, 3D/PBR, or full wet-paint simulation. The engine remains in the display-independent document library. All factory resources were created for Graphite.

## Verification and current performance

The strict Linux Release suite runs BGFX OpenGL and Vulkan, including seeded agent replay and all twelve presets generating distinct pixel swatches. The offline document-only suite includes curve, grain, taper, brush archive integrity, eraser and smudge tests. On the actual Linux editor canvas, Paint, Eraser, Smudge, curve preview cancellation and Undo were exercised.

One local software-rendered Vulkan `graphite-benchmark 4k8` comparison (3840×2160, eight layers, seven short strokes, same default brush parameters):

| Measurement | Previous e544275 | Brush Studio |
| --- | ---: | ---: |
| CPU stroke median | 2.41 ms | 2.89 ms |
| CPU stroke p95 (seven samples) | 6.12 ms | 4.76 ms |
| Peak process RSS | 1124.86 MiB | 1124.86 MiB |

This is CPU stroke work inside a synthetic 4K scenario, not end-to-end stylus latency or an RTX measurement. The median was slower in this sample; seven strokes are not sufficient to claim a tail-latency improvement. No native Windows, macOS, RTX 3060 or physical stylus measurements were collected for this revision.

The final strict Linux gate passed **30/30** tests and document-only passed **11/11**. The native panel smoke verified drawing and clearing the isolated pad without changing the real canvas or the GSP, retaining favourites after restart, duplicating a named brush, byte-identical export, re-import and persistent custom previews. Reproduce it with [BrushStudioSmoke.py](../apps/editor/tests/BrushStudioSmoke.py).
