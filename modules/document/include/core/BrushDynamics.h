#pragma once

#include <array>
#include <cstdint>
#include <memory>

namespace core {
class BrushTipTexture;

enum class BrushDeposit { BuildUp, EvenOpacity };
using PressureCurve = std::array<float, 4>;
inline constexpr PressureCurve LinearPressure{0.0f, 1.0f/3.0f, 2.0f/3.0f, 1.0f};

// Curves contain responses at pressure 0, 1/3, 2/3, and 1.
// Taper lengths and stationary grain period are in document pixels.
struct BrushDynamics {
    PressureCurve sizeCurve = LinearPressure;
    PressureCurve opacityCurve = LinearPressure;
    PressureCurve flowCurve = LinearPressure;
    bool pressureFlow = false;
    float taperStart = 0, taperEnd = 0, taperFloor = 0.15f;
    float angle = 0;
    bool followDirection = false;
    float jitterSize = 0, jitterOpacity = 0, jitterAngle = 0;
    std::uint32_t seed = 0;
    std::shared_ptr<const BrushTipTexture> grainTexture;
    float grainScale = 24, grainDepth = .75f;
    BrushDeposit deposit = BrushDeposit::BuildUp;
    bool operator==(const BrushDynamics&) const = default;
};

// Clamp malformed or out-of-range parameters from callers before a stroke.
BrushDynamics NormalizeBrushDynamics(BrushDynamics dynamics);
float PressureResponse(const PressureCurve& curve, float pressure) noexcept;
float BrushTaper(float distance, float length, float floor) noexcept;

struct BrushDabVariation {
    float scale = 1, opacity = 1, angle = 0;
};
BrushDabVariation VaryBrushDab(const BrushDynamics& dynamics, std::uint32_t ordinal,
                              float localDirectionDegrees) noexcept;
float CanvasGrainCoverage(const BrushDynamics& dynamics, float canvasX, float canvasY) noexcept;

} // namespace core
