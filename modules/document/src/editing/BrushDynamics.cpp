#include "core/BrushDynamics.h"
#include "core/BrushTipTexture.h"

#include <algorithm>
#include <cmath>

namespace core {
namespace {
float Limit(float value, float minimum, float maximum, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
}
float HashUnit(std::uint32_t seed, std::uint32_t ordinal, std::uint32_t channel) noexcept {
    auto bits = seed ^ (ordinal * 0x9e3779b9u) ^ channel;
    bits ^= bits >> 16;
    bits *= 0x7feb352du;
    bits ^= bits >> 15;
    bits *= 0x846ca68bu;
    bits ^= bits >> 16;
    return static_cast<float>(bits >> 8) / 16777216.0f;
}
} // namespace

BrushDynamics NormalizeBrushDynamics(BrushDynamics dynamics) {
    for (auto* curve : {&dynamics.sizeCurve, &dynamics.opacityCurve, &dynamics.flowCurve})
        for (std::size_t i = 0; i < curve->size(); ++i)
            (*curve)[i] = Limit((*curve)[i], 0.0f, 1.0f, LinearPressure[i]);
    dynamics.taperStart = Limit(dynamics.taperStart, 0.0f, 2048.0f, 0.0f);
    dynamics.taperEnd = Limit(dynamics.taperEnd, 0.0f, 2048.0f, 0.0f);
    dynamics.taperFloor = Limit(dynamics.taperFloor, 0.0f, 1.0f, .15f);
    dynamics.angle = Limit(dynamics.angle, -360.0f, 360.0f, 0.0f);
    dynamics.jitterSize = Limit(dynamics.jitterSize, 0.0f, 1.0f, 0.0f);
    dynamics.jitterOpacity = Limit(dynamics.jitterOpacity, 0.0f, 1.0f, 0.0f);
    dynamics.jitterAngle = Limit(dynamics.jitterAngle, 0.0f, 180.0f, 0.0f);
    dynamics.grainScale = Limit(dynamics.grainScale, 1.0f, 4096.0f, 24.0f);
    dynamics.grainDepth = Limit(dynamics.grainDepth, 0.0f, 1.0f, .75f);
    if (dynamics.deposit != BrushDeposit::EvenOpacity) dynamics.deposit = BrushDeposit::BuildUp;
    return dynamics;
}

float PressureResponse(const PressureCurve& curve, float pressure) noexcept {
    pressure = Limit(pressure, 0.0f, 1.0f, 1.0f);
    // Preserve exact existing behavior for the neutral mapping.
    if (curve == LinearPressure) return pressure;
    const float lane = pressure * 3.0f;
    const int index = std::min(static_cast<int>(lane), 2);
    return std::lerp(curve[index], curve[index + 1], lane - index);
}

float BrushTaper(float distance, float length, float floor) noexcept {
    return length <= 0.0f ? 1.0f : std::lerp(floor, 1.0f, std::clamp(distance / length, 0.0f, 1.0f));
}

BrushDabVariation VaryBrushDab(const BrushDynamics& dynamics, std::uint32_t ordinal,
                              float localDirectionDegrees) noexcept {
    BrushDabVariation result;
    if (dynamics.jitterSize > 0.0f)
        result.scale += dynamics.jitterSize * (2.0f * HashUnit(dynamics.seed, ordinal, 0xa550005bu) - 1.0f);
    if (dynamics.jitterOpacity > 0.0f)
        result.opacity -= dynamics.jitterOpacity * HashUnit(dynamics.seed, ordinal, 0x519f0037u);
    result.angle = dynamics.angle + (dynamics.followDirection ? localDirectionDegrees : 0.0f);
    if (dynamics.jitterAngle > 0.0f)
        result.angle += dynamics.jitterAngle * (2.0f * HashUnit(dynamics.seed, ordinal, 0xb68e6bf3u) - 1.0f);
    return result;
}

float CanvasGrainCoverage(const BrushDynamics& dynamics, float canvasX, float canvasY) noexcept {
    if (!dynamics.grainTexture || dynamics.grainDepth == 0.0f) return 1.0f;
    const auto phase = [scale = dynamics.grainScale](float pixel) {
        const float t = pixel / scale;
        return 2.0f * (t - std::floor(t)) - 1.0f;
    };
    return std::lerp(1.0f, dynamics.grainTexture->Coverage(phase(canvasX), phase(canvasY)), dynamics.grainDepth);
}

} // namespace core
