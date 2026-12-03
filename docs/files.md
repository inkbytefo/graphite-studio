# Files and recovery

## Choose the right file

| File | What it represents |
| --- | --- |
| **GSP** | Editable Graphite project: source pixels, layers, groups, masks and supported layer properties, visible crop, and PPI. |
| **PNG** | Flattened export with alpha and, when supplied by the document, pixel-density metadata. |
| **JPEG** | Flattened lossy export without an alpha channel. |
| **BMP / TGA** | Flattened raster export. Viewers differ in how they interpret transparency. |
| **GBRUSH** | Versioned brush recipe, optionally including embedded grayscale tip and grain coverage. This is not a project or an executable extension. |

File import is handled by the bundled stb decoder. Common inputs include PNG, JPEG, BMP, TGA, and flattened PSD raster data. PSD layers, text, masks, and effects are not imported as editable objects. GSP is the format for lossless layered round trips in Graphite.

## Project boundaries

The current GSP reader accepts format versions 1–9. The writer chooses the version required by the document's contents. Vector layers require v9 and preserve cubic geometry and stroke/fill styles. Raster painting still saves the result of painting, not brush paths or dependencies on `.gbrush` files. The current undo timeline, live selection, external references, guides, window layout, and print proof are not part of the file.

The document core rejects either axis over 8,192 pixels or total area over 32 Mi pixels. The layer stack also limits layer count, nested groups, and raster memory. These are upper bounds, not a promise that every maximal document can render under a given GPU/driver budget. Painting, composition, and export operate on 8-bit channels.

Save and export are separate operations. Cropping changes visible bounds and output size without deleting source pixels in GSP. Setting PPI does not resample the document. Physical output depends on the print software and printer; The on-screen fit preview is not a calibrated print proof.

## Save, export, recovery

The editor stages output before publishing it. Large save/export jobs can report progress or be canceled before publication. If the document changes after a save snapshot was captured, that older snapshot can still finish, but it does not make newer edits clean. The desktop can offer recovery checkpoints from its local configuration area; use **File → Recover document** and then explicitly save the recovered project. A checkpoint is not a replacement for saving a project.

Source of truth: [project codec](../modules/document/src/storage/ProjectFile.cpp), [document limits](../modules/document/include/core/Document.h), [image codecs](../modules/document/src/storage/Image.cpp), [file transfers](../apps/editor/src/workspace/FileTransfers.cpp).


## SVG interchange

Graphite accepts a bounded, self-contained subset: paths with M/L/H/V/C/S/Q/T/Z (both cases), rectangle, ellipse, circle, line, polygon, polyline, groups; solid hex fills/strokes or none; fill rules and opacity; stroke caps/joins; translate/scale/rotate/matrix. A non-uniform or skewed stroked transform must be converted to outlines first. SVG paths use top-left-origin pixel-edge coordinates. Limits include 512 KiB, 128 shapes and 4096 anchors per vector layer. Unsupported elements and attributes are rejected explicitly; the reader does not load remote resources, fonts, scripts, images or XML entities. CSS, gradients, masks, text, filters, and elliptical path arcs are outside this first subset. Use SVG for editable paths, not for a flattened representation of a mixed document.
