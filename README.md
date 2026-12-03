# Graphite Studio

Graphite Studio is a native 2D raster painting and image-editing application with a local automation interface. The desktop editor and `graphite-agent` share the same document model and editing commands. Documents are RGBA8; BGFX composites layers for the editor, previews, and exports.

## What works today

- **Paint:** pressure-aware brushes, eraser, Smudge, cubic brush paths, linear and radial gradients, selection fill, and a Brush Studio with 12 factory presets and portable `.gbrush` recipes.
- **Edit:** raster and adjustment layers, groups, masks, clipping, non-destructive crop and raster-layer transforms, plus undo/redo. Adjustment tools include levels, curves, hue/saturation, black and white, and brightness/contrast.
- **Workspace:** one dockable editor layout with optional Brush Shelf, Navigator, reference, rulers and guides, and print proof.
- **Vectors:** editable Bézier paths, shapes, and separate fills and strokes on vector layers. Import/export the supported SVG subset without baking the paths into pixels.
- **Files:** use `.gsp` for editable layered projects. Open supported raster images, including flattened PSD data, and export PNG, JPEG, BMP, or TGA. Print proof is on-screen only, not calibrated printing.
- **Automation:** standalone JSON Lines and MCP modes, plus an opt-in live editor session where document edits are proposed for desktop approval.

This branch is 2D only. It does not provide layered PSD interchange, ICC-managed soft proofing, 16-bit editing, native Wayland, or a 3D painting workspace.

## Start here

| If you want to… | Read |
| --- | --- |
| Build the app, choose a backend, or run tests | [Build and testing](docs/build-and-testing.md) |
| Paint, organize layers, or choose a workspace | [Desktop guide](docs/desktop.md) |
| Use JSON Lines, MCP, or connect an agent | [Local automation](docs/automation.md) |
| Understand the codebase and its boundaries | [Architecture](docs/architecture.md) |
| Understand import, export, and recovery | [Files and recovery](docs/files.md) |

Quick check of the document engine without graphics dependencies:

```sh
cmake --preset document-only
cmake --build --preset document-only
ctest --preset document-only
```

The desktop and agent use additional pinned dependencies. See the build guide before configuring either target. Test results on software rendering do not establish GPU or tablet performance.

## Repository

`apps/editor` and `apps/agent` are the two entry points. `modules/document` is the display-independent core; `modules/graphics` and `modules/render2d` handle the device and compositor. `modules/settings` and `modules/platform` isolate backend preferences and platform utilities. Tests, CI, benchmarks, and asset tooling live in their own directories.

Vendored third-party notices are retained with the [stb sources](thirdparty/stb/). Fetched dependencies carry their own license notices.

### Web alpha (v5)

Build and test the browser editor and installable PWA using the [web guide](docs/web.md).
