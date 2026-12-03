#include "gui/CanvasView.h"
#include "render2d/VisibleSmudge.h"
#include <algorithm>
#include <cmath>

namespace gui {

void CanvasView::EndGesture(bool cancel) {
    CancelPaintDraft();
    ResetVectorInteraction();
    if (!m_Document) return;
    auto& stack = m_Document->layers;
    if (m_Gesture == Gesture::Paint) m_Paint.End(cancel);
    m_Polygon.clear();
    if (m_Gesture == Gesture::Marquee) {
        if (!cancel && m_Dragged) {
            if (m_Ellipse) core::commands::SelectEllipse(*m_Document, m_SelectionDraft, m_SelectionGestureMode);
            else core::commands::SelectRectangle(*m_Document, m_SelectionDraft, m_SelectionGestureMode);
        } else if (!cancel && m_SelectionGestureMode == core::commands::SelectionMode::Replace) {
            core::commands::SetSelection(*m_Document, {});
        }
        m_SelectionDraft = {};
    }
    if (m_Gesture == Gesture::Lasso) {
        if (!cancel && m_Lasso.size() >= 3)
            core::commands::SelectPolygon(*m_Document, m_Lasso, m_SelectionGestureMode);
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

    if (hovered && !Busy() && io.MouseWheel) ZoomAt(SteppedZoom(m_View->zoom, io.MouseWheel > 0), mouse);
    const float zoom = m_View->zoom;
    const auto pixel = ToDocument(mouse);
    const auto bounds = DisplayBounds();
    const bool inside = pixel.x >= bounds.x && pixel.y >= bounds.y &&
        pixel.x < bounds.x + bounds.w && pixel.y < bounds.y + bounds.h;
    m_Pixel = hovered && inside ? pixel : ImVec2{-1, -1};
    const bool pan = m_Tool == Tool::Hand || ImGui::IsKeyDown(ImGuiKey_Space);
    if (m_Tool == Tool::Vector && m_Gesture == Gesture::None &&
        ((!pan && !ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) || m_Vector.dragging || m_Vector.penDown || m_Vector.shapeDown) &&
        HandleVectorInput(hovered, inside, pixel)) return;
    if (m_Gesture == Gesture::None && (!pan || HasPaintDraft()) &&
        (m_Tool == Tool::Gradient || m_Tool == Tool::BrushPath) &&
        HandlePaintDraftInput(hovered, inside, pixel)) return;
    const auto composition = [&] {
        using Mode = core::commands::SelectionMode;
        if (io.KeyShift && io.KeyAlt) return Mode::Intersect;
        if (io.KeyShift) return Mode::Add;
        if (io.KeyAlt) return Mode::Subtract;
        return m_SelectionMode;
    };
    if (m_Tool == Tool::Lasso && m_PolygonTool && m_Gesture == Gesture::None &&
        (!m_Polygon.empty() || (!pan && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
        if (hovered && inside && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (m_Polygon.empty()) m_SelectionGestureMode = composition();
            const std::array<float, 2> point{pixel.x, pixel.y};
            if (m_Polygon.size() < 4096 && (m_Polygon.empty() ||
                std::hypot(point[0] - m_Polygon.back()[0], point[1] - m_Polygon.back()[1]) * zoom > 1.0f))
                m_Polygon.push_back(point);
        }
        if (m_Polygon.size() >= 3 && (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
            (hovered && inside && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)))) {
            core::commands::SelectPolygon(*m_Document, m_Polygon, m_SelectionGestureMode);
            m_Polygon.clear();
        }
        return;
    }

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
            if (m_Tool == Tool::Brush || m_Tool == Tool::Eraser || m_Tool == Tool::Smudge) {
                auto brush = m_Brush;
                brush.erase = m_Tool == Tool::Eraser;
                brush.smudge = m_Tool == Tool::Smudge;
                m_SmudgeCaptureFailed = false;
                if (brush.smudge && m_SampleVisibleSmudge && !stack.EditingMask() &&
                    core::commands::CanPaint(*m_Document)) {
                    brush.smudgeSource = render2d::CaptureVisibleSmudge(m_Compositor, stack);
                    if (!brush.smudgeSource) {
                        m_SmudgeCaptureFailed = true;
                        return;
                    }
                }
                m_StrokePressure = m_PenPressure;
                if (m_Paint.Begin(*m_Document, brush, pixel.x, pixel.y, m_StrokePressure.value_or(1.0f)))
                    m_Gesture = Gesture::Paint;
            } else if (m_Tool == Tool::Move && layer && layer->image && !layer->props.locked && layer->props.visible) {
                m_Gesture = Gesture::Move;
                m_MoveLayer = layer->id;
                m_MoveX = layer->props.x;
                m_MoveY = layer->props.y;
                m_DragStart = pixel;
            } else if (m_Tool == Tool::Marquee) {
                m_Gesture = Gesture::Marquee;
                m_DragStart = pixel;
                m_SelectionGestureMode = composition();
                m_SelectionDraft = {};
            } else if (m_Tool == Tool::Lasso) {
                m_Gesture = Gesture::Lasso;
                m_SelectionGestureMode = composition();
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
        if (m_PenPressure) m_StrokePressure = m_PenPressure;
        m_Paint.Continue(x, y, m_StrokePressure.value_or(1.0f));
    } else if (m_Gesture == Gesture::Pan) {
        m_View->pan = {m_DragPan.x + mouse.x - m_DragStart.x, m_DragPan.y + mouse.y - m_DragStart.y};
    } else if (m_Gesture == Gesture::Zoom) {
        const float delta = mouse.x - m_DragStart.x;
        const float value = !down && !m_Dragged
            ? SteppedZoom(m_StartZoom, !io.KeyAlt) : m_StartZoom * std::exp(delta * 0.008f);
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
        m_SelectionDraft = {x, y, right - x, bottom - y};
    }
    if (!down) EndGesture();
}

} // namespace gui
