# Graphite Studio Web
The v5 web alpha compiles Graphite's C++ document, brush, undo history and GSP/SVG code to single-threaded WebAssembly. A browser-native shell maps mouse, touch and pen input to that same core and draws the result with Canvas 2D. There is no server dependency for editing, no WebGPU/BGFX web backend, no desktop CLI/MCP in the browser, and no accounts or cloud sync. Native desktop targets remain unchanged.

## Run or install
Build with [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) 4.0.23, CMake, Ninja and Python 3:

```sh
source /path/to/emsdk/emsdk_env.sh
bash ci/web.sh
python3 -m http.server 8091 -d build/web/site
```

Open `http://localhost:8091` for local development. For phone/tablet install, serve the contents of `build/web/site` from **HTTPS**. A subdirectory such as `/graphite/` works; preserve the trailing slash. Serve `.wasm` as `application/wasm`; prefer revalidation for `sw.js`. Do not open the HTML as a file URL. The GitHub Web editor workflow runs the browser checks and uploads the static package.

- **iPhone/iPad:** Safari → Share → Add to Home Screen → leave “Open as Web App” enabled when present. Launch the icon while online once so that its offline cache can finish.
- **Chrome/Edge:** use Install in Graphite when the browser offers it or the browser's Install / Add to home screen command.
- Project recovery uses IndexedDB and is local to the site's browser storage. Browser tabs, profiles, private browsing and installed apps may not share the same storage. Storage can be cleared or evicted; use **Save GSP** for a durable copy.

## Editing and compatibility
Open GSP or the v4 SVG subset, draw with the Graphite brush/eraser, create vector rectangles and ellipses, move vector anchors, toggle layers, undo/redo, download GSP and export PNG or the active compatible vector layer as SVG. Existing supported layers, crops, transforms, group hierarchy and masks can render without flattening; this UI does not author all desktop features. Adjustment and clipping projects are rejected without replacing the current document. The web build is limited to 2048 × 2048, 32 layers and 64 MiB GSP (512 KiB SVG). Canvas anti-aliasing and compositing can differ from the desktop BGFX/Blend2D output. Browser tests compare exact exports within one engine, not between renderers.

## Acceptance
Install Playwright and its Chromium, Firefox and WebKit browsers. From the repository root, run:

```sh
ENGINE=chromium node apps/web/tests/acceptance.cjs
ENGINE=firefox node apps/web/tests/acceptance.cjs
ENGINE=webkit node apps/web/tests/acceptance.cjs
MOBILE=1 ENGINE=chromium node apps/web/tests/acceptance.cjs
MOBILE=1 ENGINE=webkit node apps/web/tests/acceptance.cjs
```

The test hosts the built site under a subpath and shuts off the origin before verifying offline reopening. The WebKit run is an engine check, not native Safari or Apple Pencil certification. Mobile viewport and touch checks are emulated, not physical installation.
