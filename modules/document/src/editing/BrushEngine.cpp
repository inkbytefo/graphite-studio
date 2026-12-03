#include "core/BrushEngine.h"
#include "core/BlendMath.h"
#include "core/BrushTipTexture.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace core {

namespace {
float Unit(float value, float fallback) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
}

// Bounded from even the narrowest supported tip and transformed canvas. If a
// very long input exceeds this replay budget, keep its live stroke instead.
constexpr std::size_t MaxRecordedDabs = 262144;
constexpr float InputLimit = Document::MaxDimension * 4.0f;
bool ValidPoint(float x, float y) {
    return std::isfinite(x) && std::isfinite(y) && std::abs(x) <= InputLimit && std::abs(y) <= InputLimit;
}
float TipDistance(BrushTip tip, float x, float y) {
    switch (tip) {
    case BrushTip::Square: return std::max(std::abs(x), std::abs(y));
    case BrushTip::Diamond: return std::abs(x) + std::abs(y);
    default: return std::sqrt(x * x + y * y);
    }
}
}

bool BrushEngine::Begin(Document& document, const BrushParams& params, float x, float y, float pressure) {
    if (!ValidPoint(x, y) || Active() || !commands::CanPaint(document)) return false;
    auto& stack = document.layers;
    auto& layer = *stack.Selected();
    if (params.smudge && params.smudgeSource) {
        const auto visible = stack.CanvasBounds();
        if (stack.EditingMask() || params.smudgeSource->bounds != visible ||
            params.smudgeSource->rgba.size() != std::size_t(visible.w) * visible.h * 4)
            return false;
    }
    m_Document = &document;
    m_Target = stack.EditingMask() ? layer.mask.get() : layer.image.get();
    m_Before = m_Target->Capture();
    m_Params = params;
    m_Params.dynamics = NormalizeBrushDynamics(params.dynamics);
    if (!m_Params.smudge) m_Params.smudgeSource.reset();
    m_Params.size = std::isfinite(params.size) ? std::clamp(params.size, 1.0f, 500.0f) : 28.0f;
    m_Params.hardness = Unit(params.hardness, .75f);
    m_Params.opacity = Unit(params.opacity, 1.0f);
    m_Params.flow = Unit(params.flow, 1.0f);
    m_Params.spacing = std::isfinite(params.spacing)
        ? std::clamp(params.spacing, BrushMinSpacing, BrushMaxSpacing) : BrushDefaultSpacing;
    m_Params.smoothing = Unit(params.smoothing, 0.0f);
    m_Params.smudgeStrength = Unit(params.smudgeStrength, .5f);
    for (auto& color : m_Params.color) color = Unit(color, 0.0f);
    const auto& props = layer.props;
    m_ToCanvas = LayerToCanvas(props.x, props.y, props.affine);
    m_ToLayer = CanvasToLayer(props.x, props.y, props.affine);
    m_Visible = stack.CanvasBounds();
    if (!document.selection.Empty()) m_Visible = Intersect(m_Visible, document.selection);
    m_Clip = Intersect(stack.SourceBounds(), m_ToLayer.Bounds(m_Visible));
    const auto pos = m_ToLayer.Map(x, y);
    m_RawX = m_LastX = pos[0];
    m_RawY = m_LastY = pos[1];
    m_RawPressure = m_LastPressure = Unit(pressure, 1.0f);
    m_UntilNext = std::max(0.25f, m_Params.size * m_Params.spacing);
    m_Changed = false;
    m_Travel = m_Direction = 0.0f;
    m_DabOrdinal = 0;
    m_InitialDabPending = m_Params.dynamics.followDirection;
    m_ReplayEndTaper = m_Params.dynamics.taperEnd > 0.0f;
    m_DabLog.clear();
    m_Coverage.clear();
    if (!m_Params.smudge && m_Params.dynamics.deposit == BrushDeposit::EvenOpacity)
        m_Coverage.resize(m_Before->size());
    m_SmudgeHasSample = false;
    m_DabAtX = m_RawX;
    m_DabAtY = m_RawY;
    if (!m_InitialDabPending) Update(EmitDab(m_LastX, m_LastY, m_LastPressure, 0.0f));
    return true;
}

void BrushEngine::Continue(float x, float y, float pressure) {
    if (!Active() || !ValidPoint(x, y)) return;
    const auto local = m_ToLayer.Map(x, y);
    const float force = Unit(pressure, 1.0f);
    if (local[0] == m_RawX && local[1] == m_RawY) {
        if (force != m_RawPressure) {
            m_LastPressure = m_RawPressure = force;
            if (!m_InitialDabPending && !m_Params.smudge &&
                (m_Params.pressureSize || m_Params.pressureOpacity || m_Params.dynamics.pressureFlow))
                Update(EmitDab(m_LastX, m_LastY, force, m_Travel));
        }
        return;
    }
    m_RawX = local[0];
    m_RawY = local[1];
    m_RawPressure = force;
    const float response = 1.0f - .85f * m_Params.smoothing;
    MoveTo(std::lerp(m_LastX, m_RawX, response), std::lerp(m_LastY, m_RawY, response), force);
}

void BrushEngine::MoveTo(float x, float y, float pressure) {
    const float dx = x - m_LastX, dy = y - m_LastY;
    const float distance = std::hypot(dx, dy);
    if (distance < 0.0001f) return;
    const float spacing = std::max(0.25f, m_Params.size * m_Params.spacing);
    const float canvasDistance = std::hypot(m_ToCanvas.x[0] * dx + m_ToCanvas.x[1] * dy,
                                            m_ToCanvas.y[0] * dx + m_ToCanvas.y[1] * dy);
    if (m_Params.dynamics.followDirection)
        m_Direction = std::atan2(dy, dx) * (180.0f / std::numbers::pi_v<float>);
    Rect changed;
    if (m_InitialDabPending) {
        changed = EmitDab(m_LastX, m_LastY, m_LastPressure, 0.0f);
        m_InitialDabPending = false;
    }
    for (; m_UntilNext <= distance; m_UntilNext += spacing) {
        const float t = m_UntilNext / distance;
        changed = Unite(changed, EmitDab(m_LastX + dx * t, m_LastY + dy * t,
            std::lerp(m_LastPressure, pressure, t), m_Travel + canvasDistance * t));
    }
    m_Travel += canvasDistance;
    m_UntilNext -= distance;
    m_LastX = x;
    m_LastY = y;
    m_LastPressure = pressure;
    Update(changed);
}

void BrushEngine::End(bool cancel) {
    if (!Active()) return;
    if (!cancel) {
        if (m_Params.smoothing > 0.0f) MoveTo(m_RawX, m_RawY, m_RawPressure);
        if (m_InitialDabPending) Update(EmitDab(m_RawX, m_RawY, m_RawPressure, 0.0f));
        if ((m_Params.smudge || m_ReplayEndTaper) &&
            std::hypot(m_RawX - m_DabAtX, m_RawY - m_DabAtY) > .0001f)
            Update(EmitDab(m_RawX, m_RawY, m_RawPressure, m_Travel));
        if (m_ReplayEndTaper && m_Changed && m_Travel > 0.0f) {
            // Preview draws the live stroke immediately. Once its true length
            // is known, replay exactly once from the original tiled snapshot.
            m_Target->Restore(m_Before);
            m_Document->layers.Touch();
            m_Changed = false;
            m_SmudgeHasSample = false;
            for (auto& tile : m_Coverage) tile.reset();
            Rect changed;
            for (const auto& dab : m_DabLog) {
                changed = Unite(changed, Stamp(dab, BrushTaper(m_Travel - dab.distance,
                    m_Params.dynamics.taperEnd, m_Params.dynamics.taperFloor)));
            }
            Update(changed);
        }
    }
    if (m_Changed) {
        if (cancel) {
            m_Target->Restore(m_Before);
            m_Document->layers.Touch();
        } else {
            commands::Commit(*m_Document, m_Params.smudge ? "Smudge stroke" :
                m_Params.erase ? "Erase stroke" : (m_Target->Channels() == 1 ? "Paint mask" : "Brush stroke"));
        }
    }
    m_Document = nullptr;
    m_Target = nullptr;
    m_Before.reset();
    m_Params.smudgeSource.reset();
    m_Coverage.clear();
    m_DabLog.clear();
}

Rect BrushEngine::EmitDab(float x, float y, float pressure, float distance) {
    m_DabAtX = x;
    m_DabAtY = y;
    const Dab dab{x, y, pressure, distance, m_Direction, m_DabOrdinal++};
    if (m_ReplayEndTaper) {
        if (m_DabLog.size() < MaxRecordedDabs) m_DabLog.push_back(dab);
        else {
            m_DabLog.clear();
            m_ReplayEndTaper = false;
        }
    }
    return Stamp(dab, 1.0f);
}

void BrushEngine::Update(Rect changed) {
    if (changed.Empty()) return;
    m_Target->Changed(changed);
    m_Document->layers.Touch();
    m_Changed = true;
}

float BrushEngine::FootprintWeight(int px, int py, const Footprint& foot, float deposit) const {
    const float dx = px + .5f - foot.x, dy = py + .5f - foot.y;
    const float u = foot.cosine * dx + foot.sine * dy, v = -foot.sine * dx + foot.cosine * dy;
    const float distance = TipDistance(m_Params.tip, u, v);
    if (distance > foot.radius) return 0.0f;
    const auto [cx, cy] = m_ToCanvas.Pixel(px, py);
    if (cx < m_Visible.x || cy < m_Visible.y || cx >= m_Visible.x + m_Visible.w ||
        cy >= m_Visible.y + m_Visible.h) return 0.0f;
    const float hardness = foot.radius * m_Params.hardness;
    const float falloff = distance <= hardness ? 1.0f : (foot.radius - distance) / (foot.radius - hardness);
    if (m_Params.tipTexture) deposit *= m_Params.tipTexture->Coverage(u / foot.radius, v / foot.radius);
    if (m_Params.dynamics.grainTexture) {
        const auto canvas = m_ToCanvas.Map(px + .5f, py + .5f);
        deposit *= CanvasGrainCoverage(m_Params.dynamics, canvas[0], canvas[1]);
    }
    return falloff * deposit * ByteToFloat(m_Document->SelectionCoverage(cx, cy));
}

const unsigned char* BrushEngine::StagedOriginal(int x, int y, float alpha) {
    constexpr int side = Raster::TileSize;
    const int width = m_Target->Width();
    const auto tileX = x / side, tileY = y / side;
    const auto tileIndex = std::size_t(tileY) * ((width + side - 1) / side) + tileX;
    const auto offset = (y % side) * side + x % side;
    auto& tile = m_Coverage[tileIndex];
    const auto next = FloatToByte(alpha);
    if (!next) return nullptr;
    if (!tile) tile = std::make_unique<CoverageTile>();
    if (next <= (*tile)[offset]) return nullptr;
    (*tile)[offset] = next;
    const int tileWidth = std::min(side, width - tileX * side);
    return (*m_Before)[tileIndex]->data() + ((y % side) * tileWidth + x % side) * m_Target->Channels();
}

Rect BrushEngine::Stamp(const Dab& dab, float endFactor) {
    const auto& d = m_Params.dynamics;
    float x = dab.x, y = dab.y;
    if (m_Params.smudge && m_Params.smudgeStrength == 0.0f) return {};
    const auto variation = VaryBrushDab(d, dab.ordinal, dab.direction);
    const float taper = BrushTaper(dab.distance, d.taperStart, d.taperFloor) * endFactor;
    const float sizePressure = m_Params.pressureSize ? PressureResponse(d.sizeCurve, dab.pressure) : 1.0f;
    if (sizePressure <= 0.0f || taper <= 0.0f) return {};
    const float size = std::clamp(m_Params.size * sizePressure * variation.scale * taper, 1.0f, 500.0f);
    const float opacity = m_Params.pressureOpacity ? PressureResponse(d.opacityCurve, dab.pressure) : 1.0f;
    const float flowPressure = d.pressureFlow ? PressureResponse(d.flowCurve, dab.pressure) : 1.0f;
    const float deposit = m_Params.opacity * m_Params.flow * opacity * flowPressure * variation.opacity * taper;
    if (deposit <= 0.0f) return {};
    const float radius = size * 0.5f;
    if (size <= 1.0f) {
        x = std::floor(x) + 0.5f;
        y = std::floor(y) + 0.5f;
    }
    const auto angle = std::remainder(variation.angle, 360.0f);
    float cosine = 1.0f, sine = 0.0f;
    if (angle == 90.0f || angle == -90.0f) {
        cosine = 0.0f;
        sine = angle > 0.0f ? 1.0f : -1.0f;
    } else if (std::abs(angle) == 180.0f) cosine = -1.0f;
    else if (angle != 0.0f) {
        const float radians = angle * (std::numbers::pi_v<float> / 180.0f);
        cosine = std::cos(radians);
        sine = std::sin(radians);
    }
    const Footprint foot{x, y, radius, cosine, sine};
    const float extent = m_Params.tip == BrushTip::Square ? radius * (std::abs(cosine) + std::abs(sine)) : radius;
    const int left = static_cast<int>(std::floor(x - extent));
    const int top = static_cast<int>(std::floor(y - extent));
    const auto bounds = Intersect(m_Clip, {left, top, static_cast<int>(std::ceil(x + extent)) - left,
                                                   static_cast<int>(std::ceil(y + extent)) - top});
    if (m_Params.smudge) return SmudgeStamp(bounds, foot, deposit);
    const int channels = m_Target->Channels();
    const int width = m_Target->Width();
    const auto color = m_Params.color;
    const float gray = m_Params.erase ? 0.0f : color[0] * 0.2126f + color[1] * 0.7152f + color[2] * 0.0722f;
    bool changed = false;
    for (int py = bounds.y; py < bounds.y + bounds.h; ++py) {
        for (int px = bounds.x; px < bounds.x + bounds.w; ++px) {
            const float alpha = FootprintWeight(px, py, foot, deposit);
            if (alpha <= 0.0f) continue;
            auto* dest = m_Target->Pixels().data() + (std::size_t(py) * width + px) * channels;
            const float effective = m_Params.erase ? alpha : alpha * color[3];
            const auto* original = m_Coverage.empty() ? dest : StagedOriginal(px, py, effective);
            if (!original) continue;
            if (channels == 1) {
                const auto value = FloatToByte(std::lerp(ByteToFloat(*original), gray, effective));
                changed |= value != *dest;
                *dest = value;
            } else if (m_Params.erase) {
                const auto value = FloatToByte(SoftErase(ByteToFloat(original[3]), effective));
                changed |= value != dest[3];
                dest[3] = value;
            } else if (effective > 0.0f) {
                float r = ByteToFloat(original[0]), g = ByteToFloat(original[1]);
                float b = ByteToFloat(original[2]), a = ByteToFloat(original[3]);
                AlphaCompositeOver(color[0], color[1], color[2], effective, r, g, b, a);
                const unsigned char value[]{FloatToByte(r), FloatToByte(g), FloatToByte(b), FloatToByte(a)};
                changed |= !std::equal(value, value + 4, dest);
                std::copy_n(value, 4, dest);
            }
        }
    }
    return changed ? bounds : Rect{};
}

Rect BrushEngine::SmudgeStamp(Rect bounds, const Footprint& foot, float deposit) {
    const int channels = m_Target->Channels(), width = m_Target->Width();
    auto& pixels = m_Target->Pixels();
    const auto at = [&](int px, int py) {
        return pixels.data() + (std::size_t(py) * width + px) * channels;
    };

    const auto* const merged = m_Params.smudgeSource.get();
    const auto sample = [&](int px, int py) -> const unsigned char* {
        if (!merged) return at(px, py);
        const auto [cx, cy] = m_ToCanvas.Pixel(px, py);
        // FootprintWeight has already clipped this mapped pixel to the same
        // visible canvas used to validate the frozen readback in Begin().
        const auto& src = merged->bounds;
        return merged->rgba.data() + (std::size_t(cy - src.y) * src.w + cx - src.x) * 4;
    };

    // Read the whole footprint before touching pixels, so local traversal order
    // cannot produce a smear. Work stays bounded by two passes over one stamp.
    double weightSum = 0.0;
    std::array<double, 4> sum{};
    for (int py = bounds.y; py < bounds.y + bounds.h; ++py) {
        for (int px = bounds.x; px < bounds.x + bounds.w; ++px) {
            const float weight = FootprintWeight(px, py, foot, 1.0f);
            if (weight == 0.0f) continue;
            const auto* src = sample(px, py);
            weightSum += weight;
            if (channels == 1) {
                sum[0] += static_cast<double>(weight) * ByteToFloat(*src);
            } else {
                const double alpha = static_cast<double>(weight) * ByteToFloat(src[3]);
                for (int i = 0; i < 3; ++i) sum[i] += alpha * ByteToFloat(src[i]);
                sum[3] += alpha;
            }
        }
    }
    if (weightSum <= 0.0) {
        m_SmudgeHasSample = false;
        return {};
    }
    std::array<float, 4> picked{};
    for (std::size_t i = 0; i < picked.size(); ++i)
        picked[i] = static_cast<float>(sum[i] / weightSum);
    if (!m_SmudgeHasSample) {
        m_SmudgeColor = picked;
        m_SmudgeHasSample = true;
        return {}; // Initial stationary pickup cannot change pixels or undo.
    }

    const auto byte = [](float unit) {
        return static_cast<unsigned char>(std::lround(std::clamp(unit, 0.0f, 1.0f) * 255.0f));
    };
    const float carryAlpha = m_SmudgeColor[3];
    std::array<float, 3> carryRgb{};
    if (carryAlpha > 0.0f)
        for (std::size_t i = 0; i < carryRgb.size(); ++i)
            carryRgb[i] = m_SmudgeColor[i] / carryAlpha;

    bool changed = false;
    if (channels == 1 || carryAlpha > 0.0f) {
        for (int py = bounds.y; py < bounds.y + bounds.h; ++py) {
            for (int px = bounds.x; px < bounds.x + bounds.w; ++px) {
                const float blend = FootprintWeight(px, py, foot, deposit) * m_Params.smudgeStrength;
                if (blend == 0.0f) continue;
                auto* dst = at(px, py);
                if (channels == 1) {
                    const auto v = byte(std::lerp(ByteToFloat(*dst), m_SmudgeColor[0], blend));
                    changed |= v != *dst;
                    *dst = v;
                } else {
                    float r = ByteToFloat(dst[0]), g = ByteToFloat(dst[1]);
                    float b = ByteToFloat(dst[2]), a = ByteToFloat(dst[3]);
                    AlphaCompositeOver(carryRgb[0], carryRgb[1], carryRgb[2], blend * carryAlpha, r, g, b, a);
                    if (byte(a) == 0) continue; // No invisible RGB injection.
                    const unsigned char next[]{byte(r), byte(g), byte(b), byte(a)};
                    changed |= !std::equal(next, next + 4, dst);
                    std::copy_n(next, 4, dst);
                }
            }
        }
    }

    // Stronger smudges carry their original color farther; acquire the new
    // footprint from the untouched read pass rather than from our own deposit.
    const float pickup = std::lerp(.75f, .25f, m_Params.smudgeStrength);
    for (std::size_t i = 0; i < picked.size(); ++i)
        m_SmudgeColor[i] = std::lerp(m_SmudgeColor[i], picked[i], pickup);
    return changed ? bounds : Rect{};
}

} // namespace core
