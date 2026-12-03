#pragma once

#include <array>

namespace core {
class Document;

namespace commands {

enum class GradientKind { Linear, Radial };

struct Gradient {
    GradientKind kind = GradientKind::Linear;
    // Canvas-space start/end. For Radial, start is the center and end sets the radius.
    float x0 = 0;
    float y0 = 0;
    float x1 = 0;
    float y1 = 0;
    std::array<float, 4> start{0, 0, 0, 1};
    std::array<float, 4> end{1, 1, 1, 1};
};

bool ValidGradient(const Gradient& gradient);
// Returns straight RGBA, interpolated in premultiplied alpha. Invalid input returns transparent.
std::array<float, 4> SampleGradient(const Gradient& gradient, float x, float y);
// Paint the active raster or its mask, limited by the crop and current selection.
bool ApplyGradient(Document& document, const Gradient& gradient);

} // namespace commands
} // namespace core
