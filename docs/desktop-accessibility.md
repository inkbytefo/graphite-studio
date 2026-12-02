# Desktop accessibility (A11)

## Keyboard and preference paths

- **Workspace → Accessibility…** (Ctrl+Shift+F6) changes interface scale from 100% to 150%, optionally keeps keyboard focus visible even after mouse interaction, and remaps commands/tools. Click **Set shortcut** to stage a binding and **Save preferences** to apply/persist it. Use **Cancel** or Esc to discard. Shortcut conflicts and reserved navigation keys are rejected; type `None` to disable an individual shortcut. Original aliases such as Ctrl+Y remain fixed and are explicitly reserved.
- On a new-document dialog initial keyboard focus goes to the Name field. Tab/Shift+Tab move between fields; Ctrl+Enter creates a valid document. Esc cancels. Use the keyboard command palette to discover document, layer, selection, view and tool commands.
- With an open document, **Ctrl+F6** cycles the available editor panels. **Workspace → Focus panel** can target a named panel directly. Tab/arrow keys navigate controls and selectable layer names. Continue to use Ctrl+Tab for ImGui's window navigation.
- Menu entries, command search, welcome hints and tool tooltips show remapped bindings. Icon-only tools and custom-rendered layer rows have stable IDs and meaningful ImGui names. Gold indicates keyboard focus; selected state is separate.
- Application scale supplements the font DPI reported by the desktop. It does not change document pixels, print PPI or exported resolution. Some dense controls still use fixed geometry; at high OS DPI use a larger window. Advanced canvas painting and direct manipulation remain pointer/tablet operations.
- Preferences live in `accessibility-v1.txt` in the app settings directory (`%APPDATA%\Graphite Studio` on Windows, `${XDG_CONFIG_HOME:-$HOME/.config}/graphite-studio` on Linux). Writes are staged atomically. Restart availability requires a writable settings directory.

## Verification and screen reader boundaries

- CTest **editor-accessibility-settings** tests shortcut parsing, rebind/disable, reserved and duplicate shortcuts, preference round-trip, and atomic preference-state rejection for malformed input.
- Linux/Xvfb: opened preferences with Ctrl+Shift+F6, loaded 135% scale and a rebound New document shortcut, confirmed the old shortcut did not activate, created a named document with keys only, used panel focus/Tab and reached the Save dialog. At 1440 × 900, Layers controls wrapped and remained visible at 135% scale.
- Dear ImGui + GLFW's OpenGL-rendered widgets do **not** currently expose an actionable native accessibility tree. These ImGui names and keyboard controls are not a Windows UI Automation or Linux AT-SPI bridge. Native file dialogs may have OS accessibility independent of the editor.
- **Windows, NVDA:** Start NVDA, enable Speech Viewer, switch to Graphite Studio, then test Tab / arrows, Ctrl+F6, command palette, new document and the accessibility dialog. Check Accessibility Insights for Windows for named child controls, roles, values and focus events. Record deployment and NVDA versions, which controls are announced, missing editor elements and native dialog behavior. **Not run on Windows.**
- **Linux, Orca:** Enable the accessibility bus in the desktop session, start Orca, and repeat the same keyboard flow. Use Accerciser to inspect the Graphite Studio accessibility tree and focus events. Check editor controls separately from any native desktop UI and record the distro, desktop, backend and software versions. **No Orca/AT-SPI session was available.** Xvfb keyboard/render checks are not screen-reader checks.
- Screen-reader acceptance remains open until a native bridge is implemented and the Windows/NVDA and Linux/Orca flows are executed. Do not mark those gates passed on a visual or keyboard-only smoke test.
