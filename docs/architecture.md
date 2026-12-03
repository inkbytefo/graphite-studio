# Graphite architecture

The desktop and agent are separate applications built around a shared 2D document model. The editor owns interaction and layout. The agent owns protocol validation and message dispatch. Both use the document commands and renderer rather than maintaining separate painting engines.

## Boundaries

| Target | Ownership |
| --- | --- |
| [`graphite_document`](../modules/document/) | CPU raster storage, immutable vector geometry and layer topology, selection, brush dynamics and paint, undo/history, GSP/image I/O, staged writes, and recovery snapshots. No window-system or GPU dependency. |
| [`graphite_gfx`](../modules/graphics/) | BGFX device, backend selection, textures, and compiled shaders. |
| [`graphite_render2d`](../modules/render2d/) | Layer composition, blend/mask/adjustment passes, raster texture caching, preview and export readback, and compositing-dependent edits. A pinned Blend2D adapter (no JIT) renders vector geometry to bounded straight-RGBA tiles for BGFX; it does not enter the offline document target. |
| [`graphite_settings`](../modules/settings/) | Persistence of the desired graphics backend. |
| [`graphite_platform`](../modules/platform/) | Native file dialog boundary used by the desktop. |
| [`GraphiteStudio`](../apps/editor/) | Window shell, workspace and tabs, input, canvas presentation, dockable panels, appearance tokens, and native accessibility integration. |
| [`graphite-agent`](../apps/agent/) | Local JSONL/MCP transport, schema and typed input decoding, editor host, and optional live session. |

```text
desktop input / local agent request
              |
        validated command
              |
 document state + undo history (CPU)
              |
       raster texture cache + vector tile rasterization
              |
     BGFX 2D composition (GPU)
              |
  canvas / bounded preview / image export
```

Ordinary CPU edits can be tested with the offline preset. Compositing-dependent operations such as merged-visible Smudge, merging, and flattened export need a renderer. A staged paint draft keeps its own preview until application, so canceling a draft does not commit to the document. GPU resources and readback are handled on the device-owning thread; asynchronous output can hand captured data to the writer.

## Application code map

- **Desktop:** `Workspace` orchestrates a frame. Document/tab lifecycle, command routing, and dock layout are separate implementation units. Canvas geometry, pointer routing, crop interactions, drawing, and paint drafts have separate responsibilities. Brush Studio separates catalog persistence and brush preview state from panel presentation.
- **Agent:** `EditorHost` owns the session/document lifecycle. Schema construction, typed argument validation, inspection, document edits, and paint edits live in separate units. See [Local automation](automation.md) for the supported interface.
- **Assets:** `resources/` holds the retained Silent Orbit artwork, SVG sources, and PNG assets used by the editor. The [brand asset tool](../tools/render_brand_assets.py) rebuilds the checked-in PNGs using Inkscape (`--marks-only` leaves the tool atlas alone); [CMake](../cmake/EmbedBrandAssets.cmake) embeds runtime assets. The compact header, splash, and window icon share the same G asset. The wide header pairs it with a separate, font-independent outline wordmark. Authoring files are intentionally kept even when only their generated output is read at runtime.

## Where a change belongs

Put document mutations in shared core command code if they do not need graphics. Put GPU behavior in graphics/render2d. The desktop owns gestures and frontend preferences; the agent owns wire-level schema and parsing. Avoid exposing ImGui/GLFW/BGFX through the document target, and verify any shared editing change through both the CPU tests and its actual application entry points. See [Build and testing](build-and-testing.md).
