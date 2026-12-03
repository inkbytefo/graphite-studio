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

using Quad = std::array<ImVec2, 4>;

Quad Corners(ImVec2 lo, ImVec2 hi) {
    return {lo, ImVec2{hi.x, lo.y}, hi, ImVec2{lo.x, hi.y}};
}

std::pair<ImVec2, ImVec2> Extent(const Quad& points) {
    ImVec2 lo = points[0], hi = points[0];
    for (const auto& p : points) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
    }
    return {lo, hi};
}

bool ClipSegment(ImVec2 p, ImVec2 q, ImVec2 lo, ImVec2 hi, float& first, float& last) {
    // Intersect the parameter interval with the two axis-aligned slabs.
    const auto slab = [&](float value, float delta, float min, float max) {
        if (delta == 0) return value >= min && value <= max;
        float a = (min - value) / delta, b = (max - value) / delta;
        if (a > b) std::swap(a, b);
        first = std::max(first, a);
        last = std::min(last, b);
        return first <= last;
    };
    return slab(p.x, q.x - p.x, lo.x, hi.x) && slab(p.y, q.y - p.y, lo.y, hi.y);
}

ImVec2 OnSegment(ImVec2 p, ImVec2 q, float t) {
    return {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t};
}

void ProjectedSelectionEdge(ImDrawList* draw, ImVec2 p, ImVec2 q, float phase) {
    const float length = std::hypot(q.x - p.x, q.y - p.y);
    if (length == 0) return;
    float first = 0.0f, last = 1.0f;
    if (!ClipSegment(p, q, draw->GetClipRectMin(), draw->GetClipRectMax(), first, last)) return;
    draw->AddLine(OnSegment(p, q, first), OnSegment(p, q, last), IM_COL32_BLACK);
    const float start = first * length, end = last * length;
    for (float dash = phase + 10.0f * std::floor((start - phase) / 10.0f); dash < end; dash += 10) {
        const float a = std::max(dash, start), b = std::min(dash + 5.0f, end);
        if (a < b) draw->AddLine(OnSegment(p, q, a / length), OnSegment(p, q, b / length), IM_COL32_WHITE);
    }
}

void FillQuad(ImDrawList* draw, Quad quad, ImU32 color) {
    // ImGui's anti-alias fringe assumes clockwise winding. Mirroring reverses it.
    const auto& a = quad[0];
    const auto& b = quad[1];
    const auto& d = quad[3];
    if ((b.x - a.x) * (d.y - a.y) < (b.y - a.y) * (d.x - a.x))
        std::swap(quad[1], quad[3]);
    draw->AddConvexPolyFilled(quad.data(), int(quad.size()), color);
}

}

void CanvasView::DrawImage(ImDrawList* draw) {
    const auto& stack = m_Document->layers;
    const auto origin = ImageOrigin();
    const auto zoom = m_View->zoom;
    const auto [x, y, w, h] = DisplayBounds();
    const ImVec2 top{origin.x + x * zoom, origin.y + y * zoom};
    const ImVec2 bottom{top.x + w * zoom, top.y + h * zoom};
    const bool oriented = Oriented();
    const auto projection = Projection();
    const ImVec2 documentMin{float(x), float(y)}, documentMax{float(x + w), float(y + h)};
    const auto project = [&](ImVec2 p) {
        return oriented ? projection.ToScreen(p) : ImVec2{origin.x + p.x * zoom, origin.y + p.y * zoom};
    };
    const auto projectQuad = [&](ImVec2 lo, ImVec2 hi) {
        auto points = Corners(lo, hi);
        for (auto& point : points) point = project(point);
        return points;
    };
    const auto canvas = projectQuad(documentMin, documentMax);
    auto viewportInDocument = Corners(draw->GetClipRectMin(), draw->GetClipRectMax());
    for (auto& p : viewportInDocument)
        p = oriented ? projection.ToDocument(p) : ImVec2{(p.x - origin.x) / zoom, (p.y - origin.y) / zoom};
    const auto [visibleMin, visibleMax] = Extent(viewportInDocument);
    if (!oriented) {
        draw->AddRectFilled({top.x - 1, top.y - 1}, {bottom.x + 4, bottom.y + 5}, IM_COL32(0, 0, 0, 100));
        Checkerboard(draw, top, bottom);
    } else {
        auto shadow = canvas;
        for (auto& point : shadow) { point.x += 3.0f; point.y += 4.0f; }
        FillQuad(draw, shadow, IM_COL32(0, 0, 0, 100));
        // Use screen-sized checker cells, but rotate the board with the image.
        // Adjacent opaque cells must not acquire anti-aliased seams.
        const auto savedFlags = draw->Flags;
        draw->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        FillQuad(draw, canvas, IM_COL32(211, 208, 201, 255));
        const float cell = 12.0f / zoom;
        const int x0 = std::max(0, int(std::floor((visibleMin.x - x) / cell)));
        const int y0 = std::max(0, int(std::floor((visibleMin.y - y) / cell)));
        const float endX = std::min(documentMax.x, visibleMax.x), endY = std::min(documentMax.y, visibleMax.y);
        for (int cy = y0; y + cy * cell < endY; ++cy) {
            for (int cx = x0 + ((x0 + cy) & 1); x + cx * cell < endX; cx += 2) {
                const ImVec2 lo{x + cx * cell, y + cy * cell};
                FillQuad(draw, projectQuad(lo, {std::min(documentMax.x, lo.x + cell),
                    std::min(documentMax.y, lo.y + cell)}), IM_COL32(173, 170, 164, 255));
            }
        }
        draw->Flags = savedFlags;
    }

    auto texture = PaintDraftTexture();
    m_NavigationTexture = {};
    if (!texture) {
        texture = m_Compositor.Render(stack, m_Transform ? &*m_Transform : nullptr);
        if (!m_Transform) m_NavigationTexture = texture;
    }
    if (texture) {
        const ImVec2 uvMin{float(x) / stack.Width(), float(y) / stack.Height()};
        const ImVec2 uvMax{float(x + w) / stack.Width(), float(y + h) / stack.Height()};
        const auto id = static_cast<ImTextureID>(texture.UiId());
        if (oriented) {
            const auto uv = Corners(uvMin, uvMax);
            draw->AddImageQuad(id, canvas[0], canvas[1], canvas[2], canvas[3], uv[0], uv[1], uv[2], uv[3]);
        } else draw->AddImage(id, top, bottom, uvMin, uvMax);
    }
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

    if (m_ShowGrid && zoom >= 6.0f && oriented) {
        constexpr auto color = IM_COL32(110, 106, 99, 80);
        const auto minX = std::max(x + 1, int(std::ceil(visibleMin.x)));
        const auto minY = std::max(y + 1, int(std::ceil(visibleMin.y)));
        const auto maxX = std::min(x + w, int(std::ceil(visibleMax.x)));
        const auto maxY = std::min(y + h, int(std::ceil(visibleMax.y)));
        for (int i = minX; i < maxX; ++i)
            draw->AddLine(project({float(i), documentMin.y}), project({float(i), documentMax.y}), color);
        for (int i = minY; i < maxY; ++i)
            draw->AddLine(project({documentMin.x, float(i)}), project({documentMax.x, float(i)}), color);
    } else if (m_ShowGrid && zoom >= 6.0f) {
        draw->PushClipRect(top, bottom, true);
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        for (float x = top.x + std::max(1.0f, std::ceil((lo.x - top.x) / zoom)) * zoom; x < hi.x; x += zoom)
            draw->AddLine({x, lo.y}, {x, hi.y}, IM_COL32(110, 106, 99, 80));
        for (float y = top.y + std::max(1.0f, std::ceil((lo.y - top.y) / zoom)) * zoom; y < hi.y; y += zoom)
            draw->AddLine({lo.x, y}, {hi.x, y}, IM_COL32(110, 106, 99, 80));
        draw->PopClipRect();
    }

    if (!oriented) draw->PushClipRect(top, bottom, true);
    const auto clipToDocument = [&](ImVec2& a, ImVec2& b) {
        float first = 0.0f, last = 1.0f;
        if (!ClipSegment(a, b, documentMin, documentMax, first, last)) return false;
        const auto end = OnSegment(a, b, last);
        a = OnSegment(a, b, first);
        b = end;
        return true;
    };
    const auto selection = m_Document->selection;
    if (!selection.Empty() && m_Document->selectionPixels) {
        const int step = std::max(1, int(std::ceil(1.5f / zoom)));
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        const float ux0 = oriented ? std::max(visibleMin.x, documentMin.x) : (lo.x - origin.x) / zoom;
        const float uy0 = oriented ? std::max(visibleMin.y, documentMin.y) : (lo.y - origin.y) / zoom;
        const float ux1 = oriented ? std::min(visibleMax.x, documentMax.x) : (hi.x - origin.x) / zoom;
        const float uy1 = oriented ? std::min(visibleMax.y, documentMax.y) : (hi.y - origin.y) / zoom;
        const int x0 = std::max(selection.x, int(std::floor(ux0)) - step);
        const int y0 = std::max(selection.y, int(std::floor(uy0)) - step);
        const int x1 = std::min(selection.x + selection.w, int(std::ceil(ux1)) + step);
        const int y1 = std::min(selection.y + selection.h, int(std::ceil(uy1)) + step);
        const auto covered = [&](int x, int y) { return m_Document->SelectionCoverage(x, y) >= 32; };
        const auto line = [&](int x, int y, int a, int b) {
            ImVec2 p{float(x), float(y)}, q{float(a), float(b)};
            if (!oriented || clipToDocument(p, q))
                draw->AddLine(project(p), project(q), ((x / step + y / step) & 1) ? IM_COL32_WHITE : IM_COL32_BLACK);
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
    } else if (!selection.Empty() && oriented) {
        const auto edges = Corners({float(selection.x), float(selection.y)},
            {float(selection.x + selection.w), float(selection.y + selection.h)});
        const float phase = std::fmod(static_cast<float>(ImGui::GetTime()) * 12.0f, 10.0f);
        for (size_t i = 0; i < edges.size(); ++i) {
            auto a = edges[i], b = edges[(i + 1) % edges.size()];
            if (clipToDocument(a, b)) ProjectedSelectionEdge(draw, project(a), project(b), phase);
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
    if (!m_SelectionDraft.Empty() && oriented) {
        const auto [x, y, w, h] = m_SelectionDraft;
        const auto outline = [&](ImVec2 a, ImVec2 b) {
            if (!clipToDocument(a, b)) return;
            draw->AddLine(project(a), project(b), IM_COL32_BLACK, 3.0f);
            draw->AddLine(project(a), project(b), IM_COL32_WHITE);
        };
        if (m_Ellipse) {
            constexpr int segments = 96;
            const auto point = [&](int i) {
                const float t = i * (6.28318530718f / segments);
                return ImVec2{x + w * (0.5f + 0.5f * std::cos(t)), y + h * (0.5f + 0.5f * std::sin(t))};
            };
            for (int i = 0; i < segments; ++i) outline(point(i), point((i + 1) % segments));
        } else {
            const auto corners = Corners({float(x), float(y)}, {float(x + w), float(y + h)});
            for (size_t i = 0; i < corners.size(); ++i) outline(corners[i], corners[(i + 1) % corners.size()]);
        }
    } else if (!m_SelectionDraft.Empty()) {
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
    const auto point = [](const auto& at) { return ImVec2{at[0], at[1]}; };
    const auto drawLine = [&](ImVec2 a, ImVec2 b) {
        if (!oriented || clipToDocument(a, b)) {
            draw->AddLine(project(a), project(b), IM_COL32_BLACK, 3.0f);
            draw->AddLine(project(a), project(b), IM_COL32_WHITE);
        }
    };
    for (const auto* points : {&m_Lasso, &m_Polygon})
        for (std::size_t i = 1; i < points->size(); ++i)
            drawLine(point((*points)[i - 1]), point((*points)[i]));
    if (!m_Polygon.empty() && m_Pixel.x >= 0) {
        const auto a = point(m_Polygon.back());
        if (oriented) drawLine(a, m_Pixel);
        else {
            const auto mouse = ImGui::GetIO().MousePos;
            draw->AddLine(project(a), mouse, IM_COL32_BLACK, 3.0f);
            draw->AddLine(project(a), mouse, IM_COL32_WHITE);
        }
    }
    if (!oriented) draw->PopClipRect();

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
            const auto projection = Projection();
            const bool oriented = Oriented();
            constexpr float square[4][2]{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            constexpr float diamond[4][2]{{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (int i = 0; i < n; ++i) {
                const float angle = i * (6.28318530718f / n);
                std::array<float, 2> p;
                if (m_Brush.tip == core::BrushTip::Square) p = map.Map(radius * square[i][0], radius * square[i][1]);
                else if (m_Brush.tip == core::BrushTip::Diamond) p = map.Map(radius * diamond[i][0], radius * diamond[i][1]);
                else p = map.Map(radius * std::cos(angle), radius * std::sin(angle));
                points[i] = oriented ? projection.ToScreen({m_Pixel.x + p[0] / m_View->zoom, m_Pixel.y + p[1] / m_View->zoom})
                    : ImVec2{mouse.x + p[0], mouse.y + p[1]};
            }
            draw->AddPolyline(points.data(), n, IM_COL32_BLACK, ImDrawFlags_Closed, 3.0f);
            draw->AddPolyline(points.data(), n, IM_COL32_WHITE, ImDrawFlags_Closed, 1.0f);
        }
    }
}

} // namespace gui
