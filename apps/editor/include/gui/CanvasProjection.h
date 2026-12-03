#pragma once

#include "imgui.h"
#include <cmath>
#include <numbers>

namespace gui {

// Source X is mirrored before a clockwise rotation in the Y-down view.
class CanvasOrientation {
public:
    CanvasOrientation() = default;
    CanvasOrientation(float angle, bool mirrored) : m_Mirror(mirrored) {
        m_Degrees = std::isfinite(angle) ? std::remainder(angle, 360.0f) : 0.0f;
        const auto radians = m_Degrees * (std::numbers::pi_v<float> / 180.0f);
        m_Cos = std::cos(radians);
        m_Sin = std::sin(radians);
        // Make the common quarter turns exact, including raster hit tests at edges.
        if (std::fmod(m_Degrees, 90.0f) == 0.0f) {
            m_Cos = std::round(m_Cos);
            m_Sin = std::round(m_Sin);
        }
    }
    float Degrees() const { return m_Degrees; }
    bool Mirrored() const { return m_Mirror; }
    bool IsIdentity() const { return m_Degrees == 0.0f && !m_Mirror; }
    ImVec2 Apply(ImVec2 v) const {
        if (m_Mirror) v.x = -v.x;
        return {m_Cos * v.x - m_Sin * v.y, m_Sin * v.x + m_Cos * v.y};
    }
    ImVec2 Inverse(ImVec2 v) const {
        const auto x = m_Cos * v.x + m_Sin * v.y;
        return {m_Mirror ? -x : x, -m_Sin * v.x + m_Cos * v.y};
    }
    ImVec2 Extent(float width, float height) const {
        const auto c = std::abs(m_Cos), s = std::abs(m_Sin);
        return {c * width + s * height, s * width + c * height};
    }

private:
    float m_Degrees = 0.0f, m_Cos = 1.0f, m_Sin = 0.0f;
    bool m_Mirror = false;
};

struct CanvasProjection {
    CanvasOrientation orientation;
    ImVec2 documentCenter, screenCenter;
    float zoom;
    ImVec2 ToScreen(ImVec2 p) const {
        const auto v = orientation.Apply({zoom * (p.x - documentCenter.x), zoom * (p.y - documentCenter.y)});
        return {screenCenter.x + v.x, screenCenter.y + v.y};
    }
    ImVec2 ToDocument(ImVec2 p) const {
        const auto v = orientation.Inverse({p.x - screenCenter.x, p.y - screenCenter.y});
        return {documentCenter.x + v.x / zoom, documentCenter.y + v.y / zoom};
    }
};

inline ImVec2 PanForZoom(ImVec2 pan, float oldZoom, float newZoom, ImVec2 anchor) {
    const float factor = newZoom / oldZoom;
    return {anchor.x + (pan.x - anchor.x) * factor, anchor.y + (pan.y - anchor.y) * factor};
}

} // namespace gui
