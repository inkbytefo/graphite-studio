#pragma once

#include <array>
#include <functional>

namespace core {
class Document;

namespace commands {

// Shade is evaluated at the transformed center of each covered layer pixel, in
// canvas coordinates. Return straight RGBA in [0,1]. An empty selection paints
// the visible canvas; an active selection is preserved and multiplies opacity.
bool PaintRaster(Document& document, const char* label,
                 const std::function<std::array<float, 4>(float, float)>& shade);

// Fill the explicit selection on the active raster or mask. A valid no-op
// succeeds without creating an undo entry.
bool FillSelection(Document& document, const std::array<float, 4>& color);

} // namespace commands
} // namespace core
