# Desktop guide

Use **File → New document** (`Ctrl+N`) or **Open project or image** (`Ctrl+O`). Save layered work as GSP with `Ctrl+S`; `Ctrl+Alt+S` exports a flat image. **File → Print size** changes the document's PPI metadata, not its pixel dimensions. See [Files and recovery](files.md) for supported formats and limits.

## Painting and selection

- Choose **Brush**, **Eraser**, or **Smudge** from Tools. Use the top bar for size, hardness, and opacity or Smudge strength. Smudge samples the active raster by default; visible-layer sampling still writes only to the active raster and is not available when painting a mask.
- Open **Workspace → Brush Studio** (`Shift+B`) to browse 12 factory brushes, favorite or duplicate recipes, try pressure in an isolated test pad, and import/export `.gbrush` files. A rotating stamp and anchored grain are independent. Size, opacity, flow, taper, spacing, and seeded variation are brush settings, not separate tools. The test pad never edits the project.
- **Brush path** builds an editable cubic preview before application. The **Gradient** tool offers linear and radial fills with foreground and background stops. Both apply to a supported layer or mask; the preview can be canceled before applying. Once applied, these are raster edits, not persistent vector objects.
- Use rectangular or elliptical marquee, freehand or polygonal lasso, or **Select → Color range**. Add, subtract, intersect, invert, expand, contract, or feather a selection. Use **Edit → Fill selection** to fill with the foreground color; a selection can also become a layer mask.

## Layers and references

Use the **Layers** dock for raster and adjustment layers, groups, clipping, visibility, and masks. Selection and layer order are independent of paint tool choice. **Layer → Transform layer** (`Ctrl+T`) edits affine layer placement rather than replacing its source pixels. **Edit → Crop canvas** changes the visible document bounds; **Reveal source canvas** restores the whole source.

**Workspace → Reference panel** opens an independently zoomable/pannable reference. It is not a layer, is not stored in GSP, and does not appear in exports.

## Workspaces

Choose **Workspace → Appearance**. The selected profile and each profile's dock layout are saved locally. **Reset workspace layout** resets only the active profile's layout.

| Workspace | Intended workflow |
| --- | --- |
| Silent Orbit | The default graphite-and-gold editor and branded welcome. |
| Atelier | A wider canvas, a dedicated reference dock, and a brush shelf populated from favorites or a starter set. |
| Blueprint | A dedicated layer inspector, adaptive pixel rulers, and view-only guides. Guide controls use visible-canvas coordinates. Guides do not snap the artwork, appear in exports, or persist in GSP. |
| Printroom | The editable canvas next to an A4-shaped grayscale or threshold proof, with orientation and margins. It does not resample or export a stencil, simulate an ICC profile, or establish physical print size. |
| Signal | High-contrast controls, named tools, a prominent keyboard focus indicator, and explicit layer states. |

## Canvas navigation

**View → Mirror canvas view** (`F4`) flips the canvas view horizontally. **Rotate canvas view left/right** (`Alt+,` / `Alt+.`) steps 15°; the **Canvas angle** slider sets an arbitrary angle. **Reset canvas orientation** returns the tab to its upright, unmirrored view. Mirroring is applied in the source axes before rotation. Each open tab keeps its own orientation. These controls do not change the document, undo history, export, or saved project.

Open **View → Navigator** for an upright overview. Its outline shows the viewport even when it is rotated or mirrored; click or drag to pan. Blueprint guides stay in document coordinates. The axis-aligned rulers return when the view is upright and unmirrored.

Use `Ctrl+K` for command search and `F11` for canvas focus. **Workspace → Accessibility** offers UI scale, focus options, and shortcut remapping. `Ctrl+F6` cycles available panels; `Ctrl+Shift+F6` opens accessibility settings. The optional native accessibility bridge is for Linux AT-SPI. See [Build and testing](build-and-testing.md) for configuration and input/platform limits.
