#include "gui/CanvasView.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>

namespace gui {
namespace {
constexpr float ZoomLevels[]{0.02f, 0.04f, 0.0625f, 0.125f, 0.25f, 0.33333f, 0.5f,
    0.66667f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 32.0f, 64.0f};

float Step(float current, bool in) {
    if (in) {
        const auto next = std::upper_bound(std::begin(ZoomLevels), std::end(ZoomLevels), current + 0.0001f);
        return next == std::end(ZoomLevels) ? ZoomLevels[std::size(ZoomLevels) - 1] : *next;
    }
    const auto previous = std::lower_bound(std::begin(ZoomLevels), std::end(ZoomLevels), current - 0.0001f);
    return previous == std::begin(ZoomLevels) ? ZoomLevels[0] : *(previous - 1);
}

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

void CanvasView::Bind(core::Document* document, ViewState* view) {
    if (m_Document == document) return;
    EndGesture();
    m_Document = document;
    m_View = view;
    m_Pixel = {-1, -1};
    m_Compositor.Invalidate();
}

bool CanvasView::Busy() const { return m_Gesture != Gesture::None; }

void CanvasView::UseTool(Tool tool) {
    EndGesture();
    m_Tool = tool;
}

void CanvasView::Fit() {
    if (!m_View) return;
    m_View->fit = true;
    m_View->pan = {};
}

void CanvasView::Actual() {
    if (!m_View) return;
    m_View->fit = false;
    m_View->zoom = 1.0f;
    m_View->pan = {};
}

void CanvasView::ZoomAt(float value, ImVec2 anchor) {
    const float zoom = std::clamp(value, ZoomLevels[0], ZoomLevels[std::size(ZoomLevels) - 1]);
    const float factor = zoom / m_View->zoom;
    anchor.x -= m_Center.x;
    anchor.y -= m_Center.y;
    m_View->pan = {anchor.x + (m_View->pan.x - anchor.x) * factor,
                   anchor.y + (m_View->pan.y - anchor.y) * factor};
    m_View->zoom = zoom;
    m_View->fit = false;
}

void CanvasView::ZoomStep(bool in) {
    if (m_View) ZoomAt(Step(m_View->zoom, in), m_Center);
}

ImVec2 CanvasView::ImageOrigin() const {
    return {m_Center.x + m_View->pan.x - m_Document->layers.Width() * m_View->zoom * 0.5f,
            m_Center.y + m_View->pan.y - m_Document->layers.Height() * m_View->zoom * 0.5f};
}

void CanvasView::EndGesture(bool cancel) {
    if (!m_Document) return;
    auto& stack = m_Document->layers;
    if (m_Gesture == Gesture::Paint) m_Paint.End(cancel);
    if (m_Gesture == Gesture::Marquee && cancel) {
        m_Document->selection = m_SelectionBefore;
        m_Document->selectionPixels = std::move(m_SelectionPixelsBefore);
    }
    m_SelectionPixelsBefore.reset();
    if (m_Gesture == Gesture::Lasso) {
        if (!cancel && m_Lasso.size() >= 3) core::commands::SelectPolygon(*m_Document, m_Lasso);
        m_Lasso.clear();
    }
    if (m_Gesture == Gesture::Move) {
        if (auto* layer = stack.Find(m_MoveLayer)) {
            if (cancel) {
                auto props = layer->props;
                props.x = m_MoveX;
                props.y = m_MoveY;
                core::commands::UpdateLayer(*m_Document, layer->id, props);
            } else {
                core::commands::Commit(*m_Document, "Move layer");
            }
        }
    }
    m_Gesture = Gesture::None;
}

void CanvasView::Sample(int x, int y) {
    const auto pixel = m_Compositor.Sample(m_Document->layers, x, y);
    if (!pixel) return;
    for (int i = 0; i < 3; ++i) m_Brush.color[i] = (*pixel)[i] / 255.0f;
    m_Brush.color[3] = 1.0f;
}

void CanvasView::HandleInput(bool hovered) {
    const auto& io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    auto& stack = m_Document->layers;
    if (Busy() && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        EndGesture(true);
        return;
    }

    if (hovered && !Busy() && io.MouseWheel) ZoomAt(Step(m_View->zoom, io.MouseWheel > 0), mouse);
    const auto origin = ImageOrigin();
    const float zoom = m_View->zoom;
    const ImVec2 pixel{(mouse.x - origin.x) / zoom, (mouse.y - origin.y) / zoom};
    const bool inside = pixel.x >= 0 && pixel.y >= 0 && pixel.x < stack.Width() && pixel.y < stack.Height();
    m_Pixel = hovered && inside ? pixel : ImVec2{-1, -1};
    const bool pan = m_Tool == Tool::Hand || ImGui::IsKeyDown(ImGuiKey_Space);

    if (!Busy() && hovered) {
        m_MouseButton = ImGuiMouseButton_Left;
        const bool middle = ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
        const bool left = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (left || middle) {
            m_PointerStart = mouse;
            m_Dragged = false;
        }
        if (middle || (pan && left)) {
            m_MouseButton = middle ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
            m_Gesture = Gesture::Pan;
            m_View->fit = false;
            m_DragStart = mouse;
            m_DragPan = m_View->pan;
        } else if (left && m_Tool == Tool::Zoom) {
            m_Gesture = Gesture::Zoom;
            m_DragStart = mouse;
            m_StartZoom = zoom;
            m_DragPan = m_View->pan;
        } else if (left && inside) {
            auto* layer = stack.Selected();
            if (m_Tool == Tool::Brush || m_Tool == Tool::Eraser) {
                auto brush = m_Brush;
                brush.erase = m_Tool == Tool::Eraser;
                if (m_Paint.Begin(*m_Document, brush, pixel.x - (layer ? layer->props.x : 0),
                                  pixel.y - (layer ? layer->props.y : 0))) {
                    m_Gesture = Gesture::Paint;
                    m_MoveX = layer->props.x;
                    m_MoveY = layer->props.y;
                }
            } else if (m_Tool == Tool::Move && layer && layer->image && !layer->props.locked && layer->props.visible) {
                m_Gesture = Gesture::Move;
                m_MoveLayer = layer->id;
                m_MoveX = layer->props.x;
                m_MoveY = layer->props.y;
                m_DragStart = pixel;
            } else if (m_Tool == Tool::Marquee) {
                m_Gesture = Gesture::Marquee;
                m_DragStart = pixel;
                m_SelectionBefore = m_Document->selection;
                m_SelectionPixelsBefore = m_Document->selectionPixels;
            } else if (m_Tool == Tool::Lasso) {
                m_Gesture = Gesture::Lasso;
                m_Lasso = {{pixel.x, pixel.y}};
            } else if (m_Tool == Tool::Eyedropper) {
                Sample(static_cast<int>(pixel.x), static_cast<int>(pixel.y));
            }
        }
    }

    if ((hovered && pan) || m_Gesture == Gesture::Pan) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (!Busy()) return;
    if (!ImGui::IsMousePosValid(&mouse) || io.AppFocusLost) {
        EndGesture();
        return;
    }

    const bool down = ImGui::IsMouseDown(m_MouseButton);
    m_Dragged |= std::hypot(mouse.x - m_PointerStart.x, mouse.y - m_PointerStart.y) >= io.MouseDragThreshold;
    if (m_Gesture == Gesture::Paint) {
        const float x = std::clamp(pixel.x, -512.0f, stack.Width() + 512.0f);
        const float y = std::clamp(pixel.y, -512.0f, stack.Height() + 512.0f);
        m_Paint.Continue(x - m_MoveX, y - m_MoveY);
    } else if (m_Gesture == Gesture::Pan) {
        m_View->pan = {m_DragPan.x + mouse.x - m_DragStart.x, m_DragPan.y + mouse.y - m_DragStart.y};
    } else if (m_Gesture == Gesture::Zoom) {
        const float delta = mouse.x - m_DragStart.x;
        const float value = !down && !m_Dragged
            ? Step(m_StartZoom, !io.KeyAlt) : m_StartZoom * std::exp(delta * 0.008f);
        m_View->zoom = m_StartZoom;
        m_View->pan = m_DragPan;
        ZoomAt(value, m_DragStart);
    } else if (m_Gesture == Gesture::Move) {
        if (auto* layer = stack.Find(m_MoveLayer)) {
            const float limit = core::Document::MaxDimension;
            const int x = std::lround(std::clamp(m_MoveX + pixel.x - m_DragStart.x, -limit, limit));
            const int y = std::lround(std::clamp(m_MoveY + pixel.y - m_DragStart.y, -limit, limit));
            if (x != layer->props.x || y != layer->props.y) {
                auto props = layer->props;
                props.x = x;
                props.y = y;
                core::commands::UpdateLayer(*m_Document, layer->id, props);
            }
        }
    } else if (m_Gesture == Gesture::Lasso) {
        const std::array<float, 2> point{std::clamp(pixel.x, 0.0f, float(stack.Width())),
            std::clamp(pixel.y, 0.0f, float(stack.Height()))};
        const auto& previous = m_Lasso.back();
        if (m_Lasso.size() < 4096 && std::hypot(point[0] - previous[0], point[1] - previous[1]) * zoom >= 2.0f)
            m_Lasso.push_back(point);
    } else if (m_Gesture == Gesture::Marquee) {
        const int x = int(std::floor(std::min(pixel.x, m_DragStart.x)));
        const int y = int(std::floor(std::min(pixel.y, m_DragStart.y)));
        const int right = int(std::ceil(std::max(pixel.x, m_DragStart.x)));
        const int bottom = int(std::ceil(std::max(pixel.y, m_DragStart.y)));
        core::commands::SetSelection(*m_Document, {x, y, right - x, bottom - y});
        if (!down && !m_Dragged) core::commands::SetSelection(*m_Document, {});
    }
    if (!down) EndGesture();
}

void CanvasView::DrawImage(ImDrawList* draw) {
    const auto& stack = m_Document->layers;
    const auto top = ImageOrigin();
    const auto zoom = m_View->zoom;
    const ImVec2 bottom{top.x + stack.Width() * zoom, top.y + stack.Height() * zoom};
    draw->AddRectFilled({top.x - 1, top.y - 1}, {bottom.x + 4, bottom.y + 5}, IM_COL32(0, 0, 0, 100));
    Checkerboard(draw, top, bottom);
    if (const auto texture = m_Compositor.Render(stack))
        draw->AddImage(static_cast<ImTextureID>(texture), top, bottom);

    if (m_ShowGrid && zoom >= 6.0f) {
        draw->PushClipRect(top, bottom, true);
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        for (float x = top.x + std::max(1.0f, std::ceil((lo.x - top.x) / zoom)) * zoom; x < hi.x; x += zoom)
            draw->AddLine({x, lo.y}, {x, hi.y}, IM_COL32(110, 106, 99, 80));
        for (float y = top.y + std::max(1.0f, std::ceil((lo.y - top.y) / zoom)) * zoom; y < hi.y; y += zoom)
            draw->AddLine({lo.x, y}, {hi.x, y}, IM_COL32(110, 106, 99, 80));
        draw->PopClipRect();
    }

    const auto selection = m_Document->selection;
    if (!selection.Empty() && m_Document->selectionPixels) {
        const int step = std::max(1, int(std::ceil(1.5f / zoom)));
        const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
        const int x0 = std::max(selection.x, int(std::floor((lo.x - top.x) / zoom)) - step);
        const int y0 = std::max(selection.y, int(std::floor((lo.y - top.y) / zoom)) - step);
        const int x1 = std::min(selection.x + selection.w, int(std::ceil((hi.x - top.x) / zoom)) + step);
        const int y1 = std::min(selection.y + selection.h, int(std::ceil((hi.y - top.y) / zoom)) + step);
        const auto covered = [&](int x, int y) { return m_Document->SelectionCoverage(x, y) >= 32; };
        const auto line = [&](int x, int y, int a, int b) {
            draw->AddLine({top.x + x * zoom, top.y + y * zoom}, {top.x + a * zoom, top.y + b * zoom},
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
        const ImVec2 a{top.x + selection.x * zoom, top.y + selection.y * zoom};
        const ImVec2 b{a.x + selection.w * zoom, a.y + selection.h * zoom};
        const float phase = std::fmod(static_cast<float>(ImGui::GetTime()) * 12.0f, 10.0f);
        SelectionEdge(draw, a, {b.x, a.y}, phase);
        SelectionEdge(draw, {b.x, a.y}, b, phase);
        SelectionEdge(draw, {a.x, b.y}, b, phase);
        SelectionEdge(draw, a, {a.x, b.y}, phase);
    }
    if (m_Lasso.size() > 1) {
        const auto point = [&](const auto& at) { return ImVec2{top.x + at[0] * zoom, top.y + at[1] * zoom}; };
        for (std::size_t i = 1; i < m_Lasso.size(); ++i) {
            draw->AddLine(point(m_Lasso[i - 1]), point(m_Lasso[i]), IM_COL32_BLACK, 3.0f);
            draw->AddLine(point(m_Lasso[i - 1]), point(m_Lasso[i]), IM_COL32_WHITE);
        }
    }
}

void CanvasView::Render(ImVec2 size) {
    if (!m_Document || size.x <= 1 || size.y <= 1) return;
    const auto top = ImGui::GetCursorScreenPos();
    m_Center = {top.x + size.x * 0.5f, top.y + size.y * 0.5f};
    if (m_View->fit) {
        const float margin = std::min(32.0f, std::min(size.x, size.y) * 0.08f);
        m_View->zoom = std::clamp(std::min((size.x - 2 * margin) / m_Document->layers.Width(),
            (size.y - 2 * margin) / m_Document->layers.Height()), ZoomLevels[0], 4.0f);
    }
    ImGui::InvisibleButton("##ImageViewport", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    HandleInput(hovered);
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(top, {top.x + size.x, top.y + size.y}, true);
    DrawImage(draw);
    if (hovered && m_Pixel.x >= 0 && (m_Tool == Tool::Brush || m_Tool == Tool::Eraser) &&
        !ImGui::IsKeyDown(ImGuiKey_Space) && m_Gesture != Gesture::Pan && core::commands::CanPaint(*m_Document)) {
        const auto mouse = ImGui::GetIO().MousePos;
        const float radius = std::max(2.0f, m_Brush.size * m_View->zoom * 0.5f);
        const int segments = std::clamp(static_cast<int>(radius / 2), 24, 96);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        draw->AddCircle(mouse, radius + 1.0f, IM_COL32_BLACK, segments);
        draw->AddCircle(mouse, radius, IM_COL32_WHITE, segments);
    }
    draw->PopClipRect();
}

} // namespace gui
