#include "core/BrushEngine.h"
#include "core/BlendMath.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>

namespace core {

namespace {
float Unit(float value, float fallback) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
}

float TipDistance(BrushTip tip, float x, float y) {
    switch (tip) {
    case BrushTip::Square: return std::max(std::abs(x), std::abs(y));
    case BrushTip::Diamond: return std::abs(x) + std::abs(y);
    default: return std::sqrt(x * x + y * y);
    }
}
}

BrushParams ApplyBrushPreset(const BrushParams& current, BrushPreset preset) {
    BrushParams result;
    result.color = current.color;
    result.erase = current.erase;
    switch (preset) {
    case BrushPreset::FineInk:
        result.size = 6; result.hardness = 1; result.spacing = .09f; result.smoothing = .30f;
        break;
    case BrushPreset::SoftShade:
        result.size = 65; result.hardness = .12f; result.flow = .22f; result.spacing = .08f;
        result.smoothing = .20f;
        break;
    case BrushPreset::SquareMarker:
        result.size = 24; result.hardness = .92f; result.flow = .60f; result.spacing = .10f;
        result.tip = BrushTip::Square; result.pressureSize = false;
        break;
    default:
        break;
    }
    return result;
}

bool BrushEngine::Begin(Document& document, const BrushParams& params, float x, float y, float pressure) {
    if (!std::isfinite(x) || !std::isfinite(y) || Active() || !commands::CanPaint(document)) return false;
    auto& stack = document.layers;
    auto& layer = *stack.Selected();
    m_Document = &document;
    m_Target = stack.EditingMask() ? layer.mask.get() : layer.image.get();
    m_Before = m_Target->Capture();
    m_Params = params;
    m_Params.size = std::isfinite(params.size) ? std::clamp(params.size, 1.0f, 500.0f) : 28.0f;
    m_Params.hardness = Unit(params.hardness, .75f);
    m_Params.opacity = Unit(params.opacity, 1.0f);
    m_Params.flow = Unit(params.flow, 1.0f);
    m_Params.spacing = std::isfinite(params.spacing)
        ? std::clamp(params.spacing, BrushMinSpacing, BrushMaxSpacing) : BrushDefaultSpacing;
    m_Params.smoothing = Unit(params.smoothing, 0.0f);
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
    Update(Stamp(m_LastX, m_LastY, m_LastPressure));
    return true;
}

void BrushEngine::Continue(float x, float y, float pressure) {
    if (!Active() || !std::isfinite(x) || !std::isfinite(y)) return;
    const auto local = m_ToLayer.Map(x, y);
    const float force = Unit(pressure, 1.0f);
    if (local[0] == m_RawX && local[1] == m_RawY) {
        if (force != m_RawPressure) {
            m_LastPressure = m_RawPressure = force;
            if (m_Params.pressureSize || m_Params.pressureOpacity)
                Update(Stamp(m_LastX, m_LastY, force));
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
    Rect changed;
    for (; m_UntilNext <= distance; m_UntilNext += spacing) {
        const float t = m_UntilNext / distance;
        changed = Unite(changed, Stamp(m_LastX + dx * t, m_LastY + dy * t,
                                      std::lerp(m_LastPressure, pressure, t)));
    }
    m_UntilNext -= distance;
    m_LastX = x;
    m_LastY = y;
    m_LastPressure = pressure;
    Update(changed);
}

void BrushEngine::End(bool cancel) {
    if (!Active()) return;
    if (!cancel && m_Params.smoothing > 0.0f)
        MoveTo(m_RawX, m_RawY, m_RawPressure);
    if (m_Changed) {
        if (cancel) {
            m_Target->Restore(m_Before);
            m_Document->layers.Touch();
        } else {
            commands::Commit(*m_Document, m_Params.erase ? "Erase stroke" :
                (m_Target->Channels() == 1 ? "Paint mask" : "Brush stroke"));
        }
    }
    m_Document = nullptr;
    m_Target = nullptr;
    m_Before.reset();
}

void BrushEngine::Update(Rect changed) {
    if (changed.Empty()) return;
    m_Target->Changed(changed);
    m_Document->layers.Touch();
    m_Changed = true;
}

Rect BrushEngine::Stamp(float x, float y, float pressure) {
    if (pressure == 0 && (m_Params.pressureSize || m_Params.pressureOpacity)) return {};
    const float size = std::max(1.0f, m_Params.size * (m_Params.pressureSize ? pressure : 1.0f));
    const float deposit = m_Params.opacity * m_Params.flow * (m_Params.pressureOpacity ? pressure : 1.0f);
    if (deposit <= 0) return {};
    const float radius = size * 0.5f;
    if (size <= 1.0f) {
        x = std::floor(x) + 0.5f;
        y = std::floor(y) + 0.5f;
    }
    const int left = static_cast<int>(std::floor(x - radius));
    const int top = static_cast<int>(std::floor(y - radius));
    const auto bounds = Intersect(m_Clip, {left, top, static_cast<int>(std::ceil(x + radius)) - left,
                                                   static_cast<int>(std::ceil(y + radius)) - top});
    const int channels = m_Target->Channels();
    const int width = m_Document->layers.Width();
    const auto color = m_Params.color;
    const float gray = m_Params.erase ? 0.0f : color[0] * 0.2126f + color[1] * 0.7152f + color[2] * 0.0722f;
    bool changed = false;
    for (int py = bounds.y; py < bounds.y + bounds.h; ++py) {
        for (int px = bounds.x; px < bounds.x + bounds.w; ++px) {
            const float dx = px + 0.5f - x, dy = py + 0.5f - y;
            const float distance = TipDistance(m_Params.tip, dx, dy);
            if (distance > radius) continue;
            const float hardness = radius * m_Params.hardness;
            const float falloff = distance <= hardness ? 1.0f : (radius - distance) / (radius - hardness);
            const auto [cx, cy] = m_ToCanvas.Pixel(px, py);
            if (cx < m_Visible.x || cy < m_Visible.y || cx >= m_Visible.x + m_Visible.w ||
                cy >= m_Visible.y + m_Visible.h) continue;
            const float coverage = ByteToFloat(m_Document->SelectionCoverage(cx, cy));
            const float alpha = falloff * deposit * coverage;
            auto* dest = m_Target->Pixels().data() + (std::size_t(py) * width + px) * channels;
            if (channels == 1) {
                const auto value = FloatToByte(std::lerp(ByteToFloat(*dest), gray,
                    alpha * (m_Params.erase ? 1.0f : color[3])));
                changed |= value != *dest;
                *dest = value;
            } else if (m_Params.erase) {
                const auto value = FloatToByte(SoftErase(ByteToFloat(dest[3]), alpha));
                changed |= value != dest[3];
                dest[3] = value;
            } else if (alpha * color[3] > 0.0f) {
                float r = ByteToFloat(dest[0]), g = ByteToFloat(dest[1]);
                float b = ByteToFloat(dest[2]), a = ByteToFloat(dest[3]);
                AlphaCompositeOver(color[0], color[1], color[2], alpha * color[3], r, g, b, a);
                const unsigned char value[]{FloatToByte(r), FloatToByte(g), FloatToByte(b), FloatToByte(a)};
                changed |= !std::equal(value, value + 4, dest);
                std::copy_n(value, 4, dest);
            }
        }
    }
    return changed ? bounds : Rect{};
}

} // namespace core
