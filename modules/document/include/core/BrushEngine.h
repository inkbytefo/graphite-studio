#pragma once

#include "core/Document.h"
#include "core/BrushDynamics.h"
#include <array>
#include <memory>
#include <vector>

namespace core {

class BrushTipTexture;
struct SmudgeSource {
    Rect bounds;
    Bytes rgba; // Immutable straight RGBA8 in visible source-canvas coordinates.
};


enum class BrushTip { Round, Square, Diamond };

inline constexpr const char* BrushTipNames[]{"Round", "Square", "Diamond"};
inline constexpr float BrushMinSpacing = 0.02f;
inline constexpr float BrushMaxSpacing = 2.0f;
inline constexpr float BrushDefaultSpacing = 0.12f;

struct BrushParams {
    float size = 28.0f;
    float hardness = 0.75f;
    float opacity = 1.0f;
    std::array<float, 4> color{0.10f, 0.09f, 0.08f, 1.0f};
    bool erase = false;
    BrushTip tip = BrushTip::Round;
    float flow = 1.0f;
    float spacing = BrushDefaultSpacing;
    float smoothing = 0.0f;
    bool pressureSize = true;
    bool pressureOpacity = true;
    bool smudge = false;
    float smudgeStrength = .5f;
    std::shared_ptr<const SmudgeSource> smudgeSource;
    std::shared_ptr<const BrushTipTexture> tipTexture;
    BrushDynamics dynamics;
};

class BrushEngine {
public:
    bool Begin(Document& document, const BrushParams& params, float x, float y, float pressure = 1.0f);
    void Continue(float x, float y, float pressure = 1.0f);
    void End(bool cancel = false);
    bool Active() const { return m_Document != nullptr; }

private:
    struct Dab {
        float x, y, pressure, distance, direction;
        std::uint32_t ordinal;
    };
    struct Footprint {
        float x, y, radius, cosine, sine;
    };
    Rect EmitDab(float x, float y, float pressure, float distance);
    Rect Stamp(const Dab& dab, float endFactor);
    float FootprintWeight(int px, int py, const Footprint& foot, float deposit) const;
    Rect SmudgeStamp(Rect bounds, const Footprint& foot, float deposit);
    const unsigned char* StagedOriginal(int x, int y, float alpha);
    void MoveTo(float x, float y, float pressure);
    void Update(Rect changed);

    Document* m_Document = nullptr;
    Raster* m_Target = nullptr;
    RasterSnapshot m_Before;
    BrushParams m_Params;
    Rect m_Clip, m_Visible;
    PixelMap m_ToCanvas, m_ToLayer;
    float m_LastX = 0, m_LastY = 0, m_UntilNext = 0, m_LastPressure = 1.0f;
    float m_RawX = 0, m_RawY = 0, m_RawPressure = 1.0f;
    bool m_Changed = false;
    bool m_InitialDabPending = false;
    bool m_ReplayEndTaper = false;
    float m_Travel = 0.0f, m_Direction = 0.0f, m_DabAtX = 0.0f, m_DabAtY = 0.0f;
    std::uint32_t m_DabOrdinal = 0;
    std::vector<Dab> m_DabLog;
    using CoverageTile = std::array<unsigned char, Raster::TileSize * Raster::TileSize>;
    std::vector<std::unique_ptr<CoverageTile>> m_Coverage;
    // RGBA reservoir is premultiplied; a mask uses the first component only.
    std::array<float, 4> m_SmudgeColor{};
    bool m_SmudgeHasSample = false;
};

} // namespace core
