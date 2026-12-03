#pragma once

#include "core/Layer.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace gui {

class CanvasView;

class NavigatorPanel {
public:
    static constexpr const char* WindowTitle = "Navigator";
    void Render(bool& open, CanvasView& canvas);
};

namespace navigator {

// Preview rectangle and one uniform source-coordinate scale. The thumbnail
// always stays north-up, even when the main canvas is mirrored or rotated.
struct Mapping {
    core::Rect document;
    ImVec2 min{}, max{};
    float scale = 0;

    bool Valid() const { return scale > 0; }
    ImVec2 Size() const { return {max.x - min.x, max.y - min.y}; }
    ImVec2 PreviewPoint(ImVec2 p) const {
        return {min.x + (p.x - document.x) * scale, min.y + (p.y - document.y) * scale};
    }
    ImVec2 DocumentPoint(ImVec2 p) const {
        return {document.x + std::clamp((p.x - min.x) / scale, 0.0f, float(document.w)),
                document.y + std::clamp((p.y - min.y) / scale, 0.0f, float(document.h))};
    }
};

inline Mapping Fit(core::Rect document, ImVec2 origin, ImVec2 room) {
    if (document.Empty() || room.x <= 0 || room.y <= 0 || !std::isfinite(room.x) || !std::isfinite(room.y))
        return {};
    const float scale = std::min(room.x / document.w, room.y / document.h);
    const ImVec2 size{document.w * scale, document.h * scale};
    const ImVec2 offset{origin.x + (room.x - size.x) * .5f, origin.y + (room.y - size.y) * .5f};
    return {document, offset, {offset.x + size.x, offset.y + size.y}, scale};
}

inline std::array<ImVec2, 2> CropUvs(core::Rect visible, core::Rect source) {
    if (source.Empty()) return {};
    return {{{float(visible.x - source.x) / source.w, float(visible.y - source.y) / source.h},
             {float(visible.x + visible.w - source.x) / source.w, float(visible.y + visible.h - source.y) / source.h}}};
}

struct Footprint {
    std::array<ImVec2, 12> points{};
    int count = 0;
};

inline Footprint ClipFootprint(const std::array<ImVec2, 4>& frame, core::Rect document) {
    if (document.Empty()) return {};
    for (const auto p : frame)
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) return {};
    Footprint clipped;
    std::copy(frame.begin(), frame.end(), clipped.points.begin());
    clipped.count = 4;
    const auto clipEdge = [&](bool vertical, bool minimum, float edge) {
        if (!clipped.count) return;
        Footprint output;
        const auto coordinate = [vertical](ImVec2 point) { return vertical ? point.x : point.y; };
        const auto inside = [minimum, edge](float value) { return minimum ? value >= edge : value <= edge; };
        auto previous = clipped.points[clipped.count - 1];
        for (int i = 0; i < clipped.count; ++i) {
            const auto point = clipped.points[i];
            const float a = coordinate(previous), b = coordinate(point);
            if (inside(a) != inside(b)) {
                const float ratio = (edge - a) / (b - a);
                output.points[output.count++] = vertical
                    ? ImVec2{edge, previous.y + (point.y - previous.y) * ratio}
                    : ImVec2{previous.x + (point.x - previous.x) * ratio, edge};
            }
            if (inside(b)) output.points[output.count++] = point;
            previous = point;
        }
        clipped = output;
    };
    clipEdge(true, true, float(document.x));
    clipEdge(true, false, float(document.x + document.w));
    clipEdge(false, true, float(document.y));
    clipEdge(false, false, float(document.y + document.h));
    return clipped;
}

} // namespace navigator
} // namespace gui
