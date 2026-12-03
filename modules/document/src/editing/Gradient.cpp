#include "core/Gradient.h"
#include "core/RasterPaint.h"

#include <algorithm>
#include <cmath>

namespace core::commands {
namespace {
using Color = std::array<float, 4>;

bool ValidColor(const Color& color) {
    return std::all_of(color.begin(), color.end(), [](float value) {
        return std::isfinite(value) && value >= 0 && value <= 1;
    });
}

Color BlendStops(const Color& start, const Color& end, double fraction) {
    if (fraction <= 0) return start;
    if (fraction >= 1) return end;

    const double from = (1 - fraction) * start[3];
    const double to = fraction * end[3];
    const double alpha = from + to;
    if (alpha == 0) return {};

    Color color{};
    for (std::size_t i = 0; i < 3; ++i)
        color[i] = static_cast<float>((start[i] * from + end[i] * to) / alpha);
    color[3] = static_cast<float>(alpha);
    return color;
}

// Precompute the drag geometry once for a complete raster operation. Double precision
// keeps subtraction, squaring and inverse scale finite for any finite float anchors.
class GradientSampler {
public:
    explicit GradientSampler(const Gradient& spec) : m_Spec(spec) {
        const double dx = double(spec.x1) - spec.x0;
        const double dy = double(spec.y1) - spec.y0;
        const double lengthSquared = dx * dx + dy * dy;
        if (spec.kind == GradientKind::Linear) {
            m_XScale = dx / lengthSquared;
            m_YScale = dy / lengthSquared;
        } else {
            m_InvRadius = 1 / std::sqrt(lengthSquared);
        }
    }

    Color operator()(float x, float y) const {
        const double dx = double(x) - m_Spec.x0;
        const double dy = double(y) - m_Spec.y0;
        const double fraction = m_Spec.kind == GradientKind::Linear
            ? dx * m_XScale + dy * m_YScale
            : std::sqrt(dx * dx + dy * dy) * m_InvRadius;
        return BlendStops(m_Spec.start, m_Spec.end, fraction);
    }

private:
    Gradient m_Spec;
    double m_XScale = 0;
    double m_YScale = 0;
    double m_InvRadius = 0;
};
} // namespace

bool ValidGradient(const Gradient& gradient) {
    return (gradient.kind == GradientKind::Linear || gradient.kind == GradientKind::Radial) &&
        std::isfinite(gradient.x0) && std::isfinite(gradient.y0) &&
        std::isfinite(gradient.x1) && std::isfinite(gradient.y1) &&
        (gradient.x0 != gradient.x1 || gradient.y0 != gradient.y1) &&
        ValidColor(gradient.start) && ValidColor(gradient.end);
}

Color SampleGradient(const Gradient& gradient, float x, float y) {
    if (!ValidGradient(gradient) || !std::isfinite(x) || !std::isfinite(y)) return {};
    return GradientSampler(gradient)(x, y);
}

bool ApplyGradient(Document& document, const Gradient& gradient) {
    if (!ValidGradient(gradient)) return false;
    return PaintRaster(document, gradient.kind == GradientKind::Linear ? "Linear gradient" : "Radial gradient",
        GradientSampler(gradient));
}

} // namespace core::commands
