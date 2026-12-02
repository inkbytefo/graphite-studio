# Graphite Studio architecture

Graphite is one repository with a CPU-only document library, a BGFX 2D renderer and two product entry points. CMake dependencies enforce ownership; folders follow the targets. The refactor does not change GSP, the JSONL/MCP protocol, or the Silent Orbit assets and theme.

| Path | Responsibility | Internal build dependencies |
| --- | --- | --- |
| `modules/document` | Raster and layer model, history, document commands, brush and selection; project codec, recovery and CPU image codecs | None |
| `modules/graphics` | BGFX device and native window bridge, resources and embedded shader programs | None |
| `modules/render2d` | Composition, passes, preview/readback, renderer-side raster cache, composite export and render-backed edits | Document, graphics |
| `modules/settings` | Read and atomically save the selected graphics backend | Document, graphics |
| `modules/platform` | Native file-dialog adapter | None |
| `apps/editor` | Desktop application wiring, workspace, view and input, accessibility, theme and assets | Renderer, settings, platform; optional agent host |
| `apps/agent` | JSONL/MCP CLI, live transport, editor host, background outputs | Renderer and document operations |
| `tests`, `benchmarks` | Executable behavior checks and performance measurements | Only the targets under test |

The CPU document owns pixels, undo snapshots and a bounded revision journal. The renderer owns GPU textures. Each renderer can independently update from a previous revision; a missed journal window triggers a full upload. A weak lifetime marker prevents a recycled raster address from reusing an old GPU texture. BGFX remains the only rendering implementation; the settings selector chooses an API inside BGFX, not another Graphite engine. A future 3D renderer can sit beside `modules/render2d` and share `modules/graphics`; no 3D code or plugin ABI is introduced here.

## Building and testing

```sh
cmake --preset document-only
cmake --build --preset document-only
ctest --preset document-only
```

This preset disables both entry points, benchmarks and dependency downloads. It requires CMake, Ninja, a C++20 toolchain and Python for the tests, not a GPU/display SDK. It checks the brush, undo/redo, project codec, recovery worker and include boundaries. The full Linux acceptance is `bash ci/linux.sh build` then `bash ci/linux.sh test`. Executable names and build-root paths are unchanged. Configure with
`-DGRAPHITE_BUILD_AGENT=OFF` for desktop without the live agent, or with
`-DGRAPHITE_BUILD_DESKTOP=OFF -DGRAPHITE_BUILD_AGENT=ON` for the CLI/MCP
agent without the desktop or ImGui. The standalone agent still needs the BGFX
renderer for GPU-backed outputs.

## Worktrees

Use one Git worktree and one build directory per active branch so CMake caches and edits stay isolated. Run `git worktree list` before creating another checkout; a branch already checked out elsewhere should be opened in its existing working directory. To open this branch without switching your existing checkout:

```sh
git fetch origin
git worktree add --track -b work/bgfx-modular-architecture ../graphite-modular origin/work/bgfx-modular-architecture
```

The parent is `work/bgfx-2d-rhi` at `08ef6d1`. Do not merge back or push to the parent branch as part of this refactor.
