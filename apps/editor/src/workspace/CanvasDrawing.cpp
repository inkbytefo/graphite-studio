#include "gui/CanvasView.h"
#include "gui/Theme.h"
#include <algorithm>
#include <cmath>

namespace gui {

namespace {
void Checkerboard(ImDrawList* draw, ImVec2 top, ImVec2 bottom) {
    constexpr float Cell = 12.0f;
    const auto clipMin = draw->GetClipRectMin(), clipMax = draw->GetClipRectMax();
    if (top.x >= clipMax.x || top.y >= clipMax.y || bottom.x <= clipMin.x || bottom.y <= clipMin.y) return;
    draw->PushClipRect(top, bottom, true);
    draw->AddRectFilled(top, bottom, IM_COL32(211, 208, 201, 255));
    const int x0 = std::max(0, int(std::floor((clipMin.x - top.x) / Cell)));
    const int y0 = std::max(0, int(std::floor((clipMin.y - top.y) / Cell)));
    const float maxX = std::min(bottom.x, clipMax.x), maxY = std::min(bottom.y, clipMax.y);
    for (int y = y0; top.y + y * Cell < maxY; ++y) {
        for (int x = x0 + ((x0 + y) & 1); top.x + x * Cell < maxX; x += 2) {
            const ImVec2 p{top.x + x * Cell, top.y + y * Cell};
            draw->AddRectFilled(p, {p.x + Cell, p.y + Cell}, IM_COL32(173, 170, 164, 255));
        }
    }
    draw->PopClipRect();
}

void SelectionEdge(ImDrawList* draw, ImVec2 p, ImVec2 q, float phase) {
    const bool horizontal = p.y == q.y;
    const float start = horizontal ? p.x : p.y;
    const float finish = horizontal ? q.x : q.y;
    const auto clipMin = draw->GetClipRectMin(), clipMax = draw->GetClipRectMax();
    const float visibleStart = std::max(start, horizontal ? clipMin.x : clipMin.y);
    const float visibleEnd = std::min(finish, horizontal ? clipMax.x : clipMax.y);
    if (visibleStart >= visibleEnd) return;
    draw->AddLine(p, q, IM_COL32_BLACK);
    float dash = start + phase + 10.0f * std::floor((visibleStart - start - phase) / 10.0f);
    for (; dash < visibleEnd; dash += 10.0f) {
        const float a = std::max(dash, visibleStart), b = std::min(dash + 5.0f, visibleEnd);
        if (b > a)
            draw->AddLine(horizontal ? ImVec2{a, p.y} : ImVec2{p.x, a},
                horizontal ? ImVec2{b, p.y} : ImVec2{p.x, b}, IM_COL32_WHITE);
    }
}
}

void CanvasView::DrawImage(ImDrawList* draw) {
    const auto& stack = m_Document->layers;
    const auto origin = ImageOrigin();
    const auto zoom = m_View->zoom;
    const auto [x, y, w, h] = DisplayBounds();
    const ImVec2 top{origin.x + x * zoom, origin.y + y * zoom};
    const ImVec2 bottom{top.x + w * zoom, top.y + h * zoom};
    draw->AddRectFilled({top.x - 1, top.y - 1}, {bottom.x + 4, bottom.y + 5}, IM_COL32(0, 0, 0, 100));
    Checkerboard(draw, top, bottom);
    auto texture = PaintDraftTexture();
    if (!texture) texture = m_Compositor.Render(stack, m_Transform ? &*m_Transform : nullptr);
    if (texture)
        draw->AddImage(static_cast<ImTextureID>(texture.UiId()), top, bottom,
            {float(x) / stack.Width(), float(y) / stack.Height()},
            {float(x + w) / stack.Width(), float(y + h) / stack.Height()});
    else {
        const auto error = m_Compositor.Error();
        if (!error.empty()) {
            const auto a = draw->GetClipRectMin(), b = draw->GetClipRectMax();
            const auto size = ImGui::CalcTextSize(error.data(), error.data() + error.size());
            const ImVec2 p{std::max(a.x + 8.0f, (a.x + b.x - size.x) * .5f), (a.y + b.y - size.y) * .5f};
            draw->AddRectFilled({p.x - 6, p.y - 4}, {p.x + size.x + 6, p.y + size.y + 4}, ImGui::GetColorU32(CanvasColor), 3);
            draw->AddText(p, ImGui::GetColorU32(theme::Editor::TextError), error.data(), error.data() + error.size());
        }
        return;
    }
    if (m_Cropping) {
        DrawCropPreview(draw, top, bottom);
        return;
    }

    if (m_ShowGrid && zoom >= 6.0f) {
        draw->PushClipRect(top, bottom, true);
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        for (float x = top.x + std::max(1.0f, std::ceil((lo.x - top.x) / zoom)) * zoom; x < hi.x; x += zoom)
            draw->AddLine({x, lo.y}, {x, hi.y}, IM_COL32(110, 106, 99, 80));
        for (float y = top.y + std::max(1.0f, std::ceil((lo.y - top.y) / zoom)) * zoom; y < hi.y; y += zoom)
            draw->AddLine({lo.x, y}, {hi.x, y}, IM_COL32(110, 106, 99, 80));
        draw->PopClipRect();
    }

    draw->PushClipRect(top, bottom, true);
    const auto selection = m_Document->selection;
    if (!selection.Empty() && m_Document->selectionPixels) {
        const int step = std::max(1, int(std::ceil(1.5f / zoom)));
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        const int x0 = std::max(selection.x, int(std::floor((lo.x - origin.x) / zoom)) - step);
        const int y0 = std::max(selection.y, int(std::floor((lo.y - origin.y) / zoom)) - step);
        const int x1 = std::min(selection.x + selection.w, int(std::ceil((hi.x - origin.x) / zoom)) + step);
        const int y1 = std::min(selection.y + selection.h, int(std::ceil((hi.y - origin.y) / zoom)) + step);
        const auto covered = [&](int x, int y) { return m_Document->SelectionCoverage(x, y) >= 32; };
        const auto line = [&](int x, int y, int a, int b) {
            draw->AddLine({origin.x + x * zoom, origin.y + y * zoom}, {origin.x + a * zoom, origin.y + b * zoom},
                ((x / step + y / step) & 1) ? IM_COL32_WHITE : IM_COL32_BLACK);
        };
        for (int y = y0; y < y1; y += step) {
            for (int x = x0; x < x1; x += step) {
                if (!covered(x, y)) continue;
                if (!covered(x - step, y)) line(x, y, x, y + step);
                if (!covered(x + step, y)) line(x + step, y, x + step, y + step);
                if (!covered(x, y - step)) line(x, y, x + step, y);
                if (!covered(x, y + step)) line(x, y + step, x + step, y + step);
            }
        }
    } else if (!selection.Empty()) {
        const ImVec2 a{origin.x + selection.x * zoom, origin.y + selection.y * zoom};
        const ImVec2 b{a.x + selection.w * zoom, a.y + selection.h * zoom};
        const float phase = std::fmod(static_cast<float>(ImGui::GetTime()) * 12.0f, 10.0f);
        SelectionEdge(draw, a, {b.x, a.y}, phase);
        SelectionEdge(draw, {b.x, a.y}, b, phase);
        SelectionEdge(draw, {a.x, b.y}, b, phase);
        SelectionEdge(draw, a, {a.x, b.y}, phase);
    }
    if (!m_SelectionDraft.Empty()) {
        const auto box = m_SelectionDraft;
        const ImVec2 a{origin.x + box.x * zoom, origin.y + box.y * zoom};
        const ImVec2 b{a.x + box.w * zoom, a.y + box.h * zoom};
        if (m_Ellipse) {
            const ImVec2 center{(a.x + b.x) / 2, (a.y + b.y) / 2};
            const ImVec2 radii{(b.x - a.x) / 2, (b.y - a.y) / 2};
            draw->AddEllipse(center, radii, IM_COL32_BLACK, 0, 0, 3);
            draw->AddEllipse(center, radii, IM_COL32_WHITE);
        } else {
            draw->AddRect(a, b, IM_COL32_BLACK, 0, 0, 3);
            draw->AddRect(a, b, IM_COL32_WHITE);
        }
    }
    const auto point = [&](const auto& at) { return ImVec2{origin.x + at[0] * zoom, origin.y + at[1] * zoom}; };
    const auto drawLine = [&](ImVec2 a, ImVec2 b) {
        draw->AddLine(a, b, IM_COL32_BLACK, 3.0f);
        draw->AddLine(a, b, IM_COL32_WHITE);
    };
    for (const auto* points : {&m_Lasso, &m_Polygon})
        for (std::size_t i = 1; i < points->size(); ++i)
            drawLine(point((*points)[i - 1]), point((*points)[i]));
    if (!m_Polygon.empty() && m_Pixel.x >= 0) drawLine(point(m_Polygon.back()), ImGui::GetIO().MousePos);
    draw->PopClipRect();
}

void CanvasView::DrawBrushCursor(ImDrawList* draw, bool hovered) const {
    if (!m_Cropping && !m_Transform && hovered && m_Pixel.x >= 0 && (m_Tool == Tool::Brush || m_Tool == Tool::Eraser || m_Tool == Tool::Smudge) &&
        !ImGui::IsKeyDown(ImGuiKey_Space) && m_Gesture != Gesture::Pan && core::commands::CanPaint(*m_Document)) {
        const auto mouse = ImGui::GetIO().MousePos;
        const float pressure = m_Brush.pressureSize && m_Gesture == Gesture::Paint
            ? m_StrokePressure.value_or(1.0f) : 1.0f;
        const float radius = std::max(2.0f, m_Brush.size * pressure * m_View->zoom * 0.5f);
        const int segments = std::clamp(static_cast<int>(radius / 2), 24, 96);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        const auto& t = m_Document->layers.Selected()->props.affine;
        if (m_Brush.tip == core::BrushTip::Round && t.scaleX == 1 && t.scaleY == 1 && t.degrees == 0) {
            draw->AddCircle(mouse, radius + 1.0f, IM_COL32_BLACK, segments);
            draw->AddCircle(mouse, radius, IM_COL32_WHITE, segments);
        } else {
            const auto map = core::LayerToCanvas(0, 0, {t.scaleX, t.scaleY, t.degrees, 0, 0});
            std::array<ImVec2, 96> points{};
            const int n = m_Brush.tip == core::BrushTip::Round ? segments : 4;
            constexpr float square[4][2]{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            constexpr float diamond[4][2]{{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (int i = 0; i < n; ++i) {
                const float angle = i * (6.28318530718f / n);
                std::array<float, 2> p;
                if (m_Brush.tip == core::BrushTip::Square) p = map.Map(radius * square[i][0], radius * square[i][1]);
                else if (m_Brush.tip == core::BrushTip::Diamond) p = map.Map(radius * diamond[i][0], radius * diamond[i][1]);
                else p = map.Map(radius * std::cos(angle), radius * std::sin(angle));
                points[i] = {mouse.x + p[0], mouse.y + p[1]};
            }
            draw->AddPolyline(points.data(), n, IM_COL32_BLACK, ImDrawFlags_Closed, 3.0f);
            draw->AddPolyline(points.data(), n, IM_COL32_WHITE, ImDrawFlags_Closed, 1.0f);
        }
    }
}

} // namespace gui
