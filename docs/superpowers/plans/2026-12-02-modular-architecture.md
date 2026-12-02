# Graphite Studio modular architecture implementation

**Goal:** Separate product entry points, CPU document and file logic, 2D rendering, and native infrastructure without changing project or agent formats.

**Architecture:** Compile-time composition, single repository, no plugin ABI. Domain data never owns native textures; renderer-side caches observe raster changes. Desktop and agent share the same document operations and 2D renderer. The worktree and every published checkpoint are isolated from the source BGFX branch.

- [x] Establish executable no-GPU acceptance: build with no fetched dependencies and exercise brush, undo, and project round-trip.
- [x] Extract raster texture caching and draw-specific code; validate BGFX compositing, color parity, and UI thumbnails.
- [x] Split desktop source into shell, workspace, input, accessibility and design owners.
- [x] Give modules independent build ownership, move product entry points/tests, and enforce one-way dependencies.
- [x] Document repository/worktree practices, run the full Linux acceptance, and publish only this branch. Track native Windows/macOS validation separately.

## Acceptance

- Offline document-only Release: 4/4; no fetched dependencies or GUI/GPU libraries linked.
- Full Linux Release: 15/15, zero skips. BGFX OpenGL and Vulkan exercised independently and matched byte for byte on the parity fixture. Independent texture caches followed raster edits, delayed updates, and undo.
- Agent-only: the CLI built without a desktop target; all three portable protocol, contract, and output checks passed.
- Desktop-only: the editor built without an agent target and passed the real Linux AT-SPI interaction smoke under BGFX Vulkan.
- Native Windows and macOS runtime, hardware GPU performance, and physical tablet acceptance were not run.
