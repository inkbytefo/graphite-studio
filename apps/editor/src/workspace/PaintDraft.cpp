#include "gui/CanvasView.h"
#include "gui/Theme.h"
#include <algorithm>
#include <cmath>

namespace gui {
namespace {
using core::commands::GradientKind;
using Point = std::array<float, 2>;

float Length(Point a, Point b) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

ImU32 Color(const std::array<float, 4>& c, float opacity = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32({c[0], c[1], c[2], c[3] * opacity});
}
}

core::commands::BrushPath CanvasView::DraftPath() const {
    return {m_PaintDraft->points, m_PathPressures[0], m_PathPressures[1]};
}

core::commands::Gradient CanvasView::DraftGradient() const {
    const auto& a = m_PaintDraft->points.front();
    const auto& b = m_PaintDraft->points.back();
    return {m_GradientMode, a[0], a[1], b[0], b[1], m_Brush.color, m_GradientEnd};
}

bool CanvasView::ApplyPaintDraft() {
    if (!m_PaintDraft || !m_Document || m_PaintDraft->forming || m_PaintDraft->handle >= 0) return false;
    const auto& stack = m_Document->layers;
    const auto* layer = stack.Selected();
    if (!layer || layer->id != m_PaintDraft->layer || stack.EditingMask() != m_PaintDraft->mask) {
        CancelPaintDraft();
        return false;
    }
    using namespace core::commands;
    bool applied = false;
    if (m_Tool == Tool::Gradient) applied = ApplyGradient(*m_Document, DraftGradient());
    else if (m_Tool == Tool::BrushPath) {
        auto brush = m_Brush;
        brush.erase = false;
        applied = ApplyBrushPath(*m_Document, DraftPath(), brush);
    }
    if (applied) CancelPaintDraft();
    return applied;
}

bool CanvasView::HandlePaintDraftInput(bool hovered, bool inside, ImVec2 pixel) {
    const auto& stack = m_Document->layers;
    const auto* layer = stack.Selected();
    const auto& io = ImGui::GetIO();
    if (m_PaintDraft && (!layer || layer->id != m_PaintDraft->layer || stack.EditingMask() != m_PaintDraft->mask ||
            io.AppFocusLost)) CancelPaintDraft();

    const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const auto zoom = m_View->zoom;
    if (!m_PaintDraft) {
        if (!hovered || !inside || !click || !core::commands::CanPaint(*m_Document)) return false;
        const Point start{pixel.x, pixel.y};
        m_PaintDraft = PaintDraft{{start, start, start, start}, layer->id, 3, stack.EditingMask(), true};
    } else if (hovered && click && !m_PaintDraft->forming && m_PaintDraft->handle == -1) {
        int near = -1;
        float closest = 13.0f;
        for (int i = 0; i < 4; ++i) {
            if (m_Tool == Tool::Gradient && i != 0 && i != 3) continue;
            const auto distance = Length(m_PaintDraft->points[i], {pixel.x, pixel.y}) * zoom;
            if (distance < closest) { near = i; closest = distance; }
        }
        m_PaintDraft->handle = near;
    }
    auto& draft = *m_PaintDraft;
    if (draft.handle >= 0 && ImGui::IsMousePosValid()) {
        constexpr auto limit = core::commands::BrushPathCoordinateLimit;
        draft.points[draft.handle] = {std::clamp(pixel.x, -limit, limit), std::clamp(pixel.y, -limit, limit)};
        if (draft.forming) {
            for (int j = 0; j < 2; ++j) {
                draft.points[1][j] = std::lerp(draft.points[0][j], draft.points[3][j], 1.0f / 3.0f);
                draft.points[2][j] = std::lerp(draft.points[0][j], draft.points[3][j], 2.0f / 3.0f);
            }
        }
        if (!down) {
            if (draft.forming && Length(draft.points[0], draft.points[3]) * zoom < 3) {
                CancelPaintDraft();
                return true;
            }
            draft.forming = false;
            draft.handle = -1;
        }
    }
    if (!io.WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
        RequestPaintDraft();
    return true;
}

void CanvasView::DrawPaintDraft(ImDrawList& draw) const {
    if (!m_PaintDraft || m_Cropping || m_Transform) return;
    const auto origin = ImageOrigin();
    const auto zoom = m_View->zoom;
    const auto at = [&](Point p) { return ImVec2{origin.x + p[0] * zoom, origin.y + p[1] * zoom}; };
    const auto& points = m_PaintDraft->points;
    const auto gold = ImGui::GetColorU32(Gold);
    const auto wire = [&](ImVec2 a, ImVec2 b, ImU32 color) {
        draw.AddLine(a, b, IM_COL32(19, 18, 13, 220), 3.0f);
        draw.AddLine(a, b, color, 1.2f);
    };
    const bool gradient = m_Tool == Tool::Gradient;
    if (gradient) {
        const auto a = at(points[0]), b = at(points[3]);
        if (m_GradientMode == GradientKind::Radial)
            draw.AddCircle(a, Length(points[0], points[3]) * zoom, gold, 0, 1.2f);
        wire(a, b, gold);
        constexpr int steps = 32;
        const auto spec = DraftGradient();
        for (int i = 0; i < steps; ++i) {
            const float t = i / float(steps), end = (i + 1) / float(steps);
            const auto x = std::lerp(spec.x0, spec.x1, t), y = std::lerp(spec.y0, spec.y1, t);
            draw.AddLine(at({x, y}), at({std::lerp(spec.x0, spec.x1, end), std::lerp(spec.y0, spec.y1, end)}),
                Color(core::commands::SampleGradient(spec, x, y)), 5);
        }
    } else {
        const auto path = core::commands::SampleBrushPath(DraftPath());
        std::vector<ImVec2> center, left, right;
        for (std::size_t i = 0; i < path.size(); ++i) {
            const auto& p = path[i];
            const auto& previous = path[i ? i - 1 : i];
            const auto& next = path[std::min(i + 1, path.size() - 1)];
            const float dx = next.x - previous.x, dy = next.y - previous.y;
            const float length = std::hypot(dx, dy);
            if (length == 0) continue;
            const float r = m_Brush.size * zoom * (m_Brush.pressureSize ? p.pressure : 1.0f) * .5f;
            const auto screen = at({p.x, p.y});
            const auto normal = ImVec2{-dy * r / length, dx * r / length};
            center.push_back(screen);
            left.push_back({screen.x + normal.x, screen.y + normal.y});
            right.push_back({screen.x - normal.x, screen.y - normal.y});
        }
        const auto polyline = [&](const auto& line, ImU32 color, float width) {
            if (line.size() >= 2) draw.AddPolyline(line.data(), static_cast<int>(line.size()), color, 0, width);
        };
        polyline(left, IM_COL32(234, 209, 163, 172), 1.1f);
        polyline(right, IM_COL32(234, 209, 163, 172), 1.1f);
        polyline(center, IM_COL32(19, 18, 13, 220), 3.0f);
        polyline(center, gold, 1.15f);
        wire(at(points[0]), at(points[1]), gold);
        wire(at(points[3]), at(points[2]), gold);
    }
    for (int i = 0; i < 4; ++i) {
        const bool end = i == 0 || i == 3;
        if (gradient && !end) continue;
        const auto p = at(points[i]);
        const float radius = end ? 5.5f : 4.5f;
        draw.AddCircleFilled(p, radius + 1.7f, IM_COL32(21, 18, 13, 230));
        draw.AddCircleFilled(p, radius, gold);
        if (!end) draw.AddCircleFilled(p, radius - 1.2f, IM_COL32(31, 27, 19, 255));
    }
}
} // namespace gui
