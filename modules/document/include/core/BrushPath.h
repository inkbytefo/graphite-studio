#pragma once

#include "core/BrushEngine.h"

#include <array>
#include <vector>

namespace core::commands {

inline constexpr float BrushPathCoordinateLimit = 2.0f * Document::MaxDimension;

// Cubic Bézier in canvas pixel-edge coordinates: anchor, two handles, anchor.
// Control points may extend beyond the visible canvas. Pressure travels linearly
// along the sampled arc length and uses the brush's normal pressure settings.
struct BrushPath {
    std::array<std::array<float, 2>, 4> points{};
    float startPressure = 1;
    float endPressure = 1;
};

struct BrushPathSample {
    float x, y, pressure;
};

// Returns an empty sequence for invalid or degenerate geometry.
std::vector<BrushPathSample> SampleBrushPath(const BrushPath& path);

// Uses the active raster/mask and normal brush blend, crop and selection rules.
// Pointer smoothing is omitted because the Bézier already defines the geometry.
bool ApplyBrushPath(Document& document, const BrushPath& path, BrushParams params);

} // namespace core::commands
