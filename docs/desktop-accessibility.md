# Desktop accessibility (A11)

## Keyboard and preference paths

- **Workspace → Accessibility…** (Ctrl+Shift+F6) changes interface scale from 100% to 150%, optionally keeps keyboard focus visible even after mouse interaction, and remaps commands/tools. Click **Set shortcut** to stage a binding and **Save preferences** to apply/persist it. Use **Cancel** or Esc to discard. Shortcut conflicts and reserved navigation keys are rejected; type `None` to disable an individual shortcut. Original aliases such as Ctrl+Y remain fixed and are explicitly reserved.
- On a new-document dialog initial keyboard focus goes to the Name field. Tab/Shift+Tab move between fields; Ctrl+Enter creates a valid document. Esc cancels. Use the keyboard command palette to discover document, layer, selection, view and tool commands.
- With an open document, **Ctrl+F6** cycles the available editor panels. **Workspace → Focus panel** can target a named panel directly. Tab/arrow keys navigate controls and selectable layer names. Continue to use Ctrl+Tab for ImGui's window navigation.
- Menu entries, command search, welcome hints and tool tooltips show remapped bindings. Gold indicates keyboard focus; selected state is separate.
- Application scale supplements the font DPI reported by the desktop. It does not change document pixels, print PPI or exported resolution. Some dense controls still use fixed geometry; at high OS DPI use a larger window. Advanced canvas painting and direct manipulation remain pointer/tablet operations.
- Preferences live in `accessibility-v1.txt` in the app settings directory (`%APPDATA%\Graphite Studio` on Windows, `${XDG_CONFIG_HOME:-$HOME/.config}/graphite-studio` on Linux). Writes are staged atomically. Restart availability requires a writable settings directory.

## Native Linux AT-SPI

Linux builds use the [GNOME ATK bridge](https://gnome.pages.gitlab.gnome.org/at-spi2-core/atk/) when the optional `atk` and `atk-bridge-2.0` development libraries are found by pkg-config. On Debian/Ubuntu, install `pkg-config libatk1.0-dev libatk-bridge2.0-dev at-spi2-core`, then reconfigure and check that CMake prints **ATK/AT-SPI enabled**. Keep `GRAPHITE_ENABLE_ATSPI=ON` (the default). No AT-SPI tree is advertised on builds missing these dependencies or without a desktop accessibility bus. `NO_AT_BRIDGE=1` disables the bridge at runtime.

The bridge exports a real application/window tree with roles, labels, screen extents on X11, focus, and enabled/checked/selected states. Main welcome, command palette, file, settings and new-document controls, editor tool buttons and named layer rows are registered from the actual ImGui widgets. A native button/layer action follows the same code path as real clicks and is rejected while the widget is unavailable or behind a modal dialog. Editing text and changing presets/sliders are still keyboard-driven; there is no native editable-text/value interface, accessibility tree for canvas pixels, or Wayland global extents.

## Verification

- CTest **editor-accessibility-settings** tests shortcut parsing, rebind/disable, reserved and duplicate shortcuts, preference round-trip, and atomic preference-state rejection for malformed input.
- Linux/Xvfb keyboard verification opened preferences, loaded 135% scale, rebound New document, created a named document with keys only, checked gold focus, and reached Save. Layer controls fit and wrap at the larger scale.
- Install `python3-gi gir1.2-atspi-2.0` to run `python3 tests/AtspiSmoke.py` from the **same graphical, AT-SPI-enabled session** as a fresh running Graphite Studio window. Leave Graphite focused at its welcome screen. The client checks actual roles, extents, focus, activation, dialog changes, the toolbar and layers over the native bus.
- A Linux/Xvfb run with AT-SPI 2.56.2 passed this full client smoke test. Orca 48.1 ran in the same session and its debug log recorded active handling of native focus events for **Brush** and **Find a command**. Audible speech was not verified.
- **Linux/Orca:** Enable the accessibility bus in your desktop session and start Orca. Open Graphite, move focus to **New document**, activate it, check naming of **Name**, **Create**, and **Cancel**, then open a document and check the editor's tool and layer names. Use Accerciser to inspect roles/focus. A diagnostic Orca run can use `orca --debug-file=/tmp/graphite-orca.log`; audible output also needs a configured Speech Dispatcher or equivalent speech backend.
- **Windows/NVDA:** Windows UI Automation and NVDA verification are deferred. The ImGui/GLFW editor does not expose a native Windows control tree at present; keyboard navigation alone is not equivalent. Future verification should use NVDA Speech Viewer and Accessibility Insights to check named roles, focus and editable values, separately from native file dialog behavior.
