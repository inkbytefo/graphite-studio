# Desktop guide

Use **File → New document** (`Ctrl+N`) or **Open project or image** (`Ctrl+O`). Save layered work as GSP with `Ctrl+S`; `Ctrl+Alt+S` exports a flat image. **File → Print size** changes the document's PPI metadata, not its pixel dimensions. See [Files and recovery](files.md) for supported formats and limits.

## Painting and selection

- Choose **Brush**, **Eraser**, or **Smudge** from Tools. Use the top bar for size, hardness, and opacity or Smudge strength. In narrow windows, **More…** holds Brush Studio and Smudge sampling. Smudge samples the active raster by default; visible-layer sampling still writes only to the active raster and is not available when painting a mask.
- Open **Workspace → Brush Studio** (`Shift+B`) to browse 12 factory brushes, favorite or duplicate recipes, try pressure in an isolated test pad, and import/export `.gbrush` files. A rotating stamp and anchored grain are independent. Size, opacity, flow, taper, spacing, and seeded variation are brush settings, not separate tools. The test pad never edits the project.
- **Brush path** builds an editable cubic preview before application. The **Gradient** tool offers linear and radial fills with foreground and background stops. Both apply to a supported layer or mask; the preview can be canceled before applying. Once applied, these are raster edits, not persistent vector objects.
- Use rectangular or elliptical marquee, freehand or polygonal lasso, or **Select → Color range**. Add, subtract, intersect, invert, expand, contract, or feather a selection. Use **Edit → Fill selection** to fill with the foreground color; a selection can also become a layer mask. Marquee and Lasso show **Make mask**, **Fill selection**, and **Deselect** when a selection exists and those commands apply. The controls stay above the canvas.

## Editable vectors

Choose **Vector** (`A`) and pick a mode in its options bar. **Vector Pen** clicks make corner nodes; click-drag to give a node Bézier handles. Click the first node to close the path, press **Enter** to finish it open, or **Esc** to cancel. **Rectangle** and **Ellipse** drag out editable shapes. Graphite creates a vector layer for your first finished shape if a vector layer isn't active.

- **Objects:** click a filled part or a visible stroke to pick a shape from the active vector layer. Drag to move it. **Delete** removes the selected shape.
- **Nodes:** first select a shape, then drag an anchor or its handles. **Ctrl-click** near a segment to split it; **Delete** removes the selected anchor. One completed gesture is one undo step.
- **Fill & stroke:** set both colors and stroke width. Alpha zero turns a paint off. Apply a style to an existing shape or change the default for new ones. Object transforms support separate horizontal/vertical scale and rotation.
- **Open project or image** opens supported SVG as a standalone vector document. **File → Import SVG as vector layer** adds it to the current document at the canvas origin. **File → Export active vector layer as SVG** exports the selected, non-empty, unmasked vector layer at normal blend/full opacity. Use **Export image** for the entire visible composition.
- GSP retains the geometry alongside raster paint, not just the rendered preview. Brush Path remains a separate raster tool.

The SVG subset is documented in [Files and recovery](files.md). Vector layers do not yet offer live text, Boolean/Shape Builder, artboards or calibrated printing. The raster canvas is still composited at source resolution; a zoomed canvas preview can show pixels even though the saved and exported curves stay vector.

## Layers and references

Use the **Layers** dock for raster and adjustment layers, groups, clipping, visibility, and masks. Selection and layer order are independent of paint tool choice. **Layer → Transform layer** (`Ctrl+T`) edits affine layer placement rather than replacing its source pixels. **Edit → Crop canvas** changes the visible document bounds; **Reveal source canvas** restores the whole source.

**Workspace → Reference panel** opens an independently zoomable/pannable reference. It is not a layer, is not stored in GSP, and does not appear in exports.

## Workspace tools

Graphite uses one matte dark appearance. The menu and command search sit above contextual tool controls; the center holds document tabs and the canvas, with tools on the left and Layers beneath the right-hand inspector. Docks are resizable and movable. **Workspace → Reset workspace layout** restores the default arrangement without changing documents. Layout is stored in `workspace-v3.ini`, separate from earlier versions.

- **Workspace → Brush Shelf** exposes favorite recipes, or a starter set when there are no favorites.
- **View → Rulers and guides** enables pixel rulers and view-only guides. They do not snap artwork or persist in GSP.
- **View → Print proof** shows an optional A4-shaped grayscale or threshold proof with orientation and margins. It does not export a stencil, simulate an ICC profile, or establish physical print size.

## Canvas navigation

**View → Mirror canvas view** (`F4`) flips the canvas view horizontally. **Rotate canvas view left/right** (`Alt+,` / `Alt+.`) steps 15°; the **Canvas angle** slider sets an arbitrary angle. **Reset canvas orientation** returns the tab to its upright, unmirrored view. Mirroring is applied in the source axes before rotation. Each open tab keeps its own orientation. These controls do not change the document, undo history, export, or saved project.

Open **View → Navigator** for an upright overview. Its outline shows the viewport even when it is rotated or mirrored; click or drag to pan. Guides stay in document coordinates. The axis-aligned rulers return when the view is upright and unmirrored.

The bottom bar shows zoom, document size, and relevant mask/view information; **Fit**, **100%**, and **Focus** stay on the right. Use `Ctrl+K` for command search and `F11` for canvas focus. **Workspace → Accessibility** offers UI scale, focus options, and shortcut remapping. `Ctrl+F6` cycles available panels; `Ctrl+Shift+F6` opens accessibility settings. The optional native accessibility bridge is for Linux AT-SPI. See [Build and testing](build-and-testing.md) for configuration and input/platform limits.


## Design references and verification

The layout takes its familiar editor organization from the [Adobe workspace overview](https://helpx.adobe.com/photoshop/desktop/get-started/learn-the-basics/workspace-overview.html). Graphite draws its own controls and keeps its original splash artwork. The Apple references informed these choices:

- [Design principles](https://developer.apple.com/design/human-interface-guidelines/design-principles), [Designing for macOS](https://developer.apple.com/design/human-interface-guidelines/designing-for-macos), [Layout](https://developer.apple.com/design/human-interface-guidelines/layout) and [Split views](https://developer.apple.com/design/human-interface-guidelines/split-views): prioritize the canvas and use restrained dividers, docking and keyboard-accessible ways to recover hidden panels.
- [Dark Mode](https://developer.apple.com/design/human-interface-guidelines/dark-mode), [Color](https://developer.apple.com/design/human-interface-guidelines/color), [Materials](https://developer.apple.com/design/human-interface-guidelines/materials) and [Typography](https://developer.apple.com/design/human-interface-guidelines/typography): distinguish surface and text roles, with opaque elevated menus rather than translucency over artwork. Graphite does not adopt Liquid Glass or redistribute Apple symbols and fonts.
- [Toolbars](https://developer.apple.com/design/human-interface-guidelines/toolbars), [Context menus](https://developer.apple.com/design/human-interface-guidelines/context-menus), [Keyboards](https://developer.apple.com/design/human-interface-guidelines/keyboards) and [Accessibility](https://developer.apple.com/design/human-interface-guidelines/accessibility): group related tools, expose relevant actions without relying on color, and keep secondary actions accessible at compact widths. These are design references, not a claim of native macOS behavior or accessibility conformance.

For the Linux native workspace smoke, use a clean 1440×900 X11 display with Pillow (XCB enabled), Tesseract and xdotool:

```sh
python3 apps/editor/tests/WorkspaceDesignSmoke.py path/to/GraphiteStudio fixture.gsp expected-export.png output-directory
```

The fixture must open on a writable paint layer without a mask. Use an expected PNG exported from that fixture. The test checks the workspace at 1440×900 and 850×550 at 100% and 150%, and verifies exact PNG and GSP bytes after view interactions and undoing a mask edit.
