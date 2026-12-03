#include "render2d/VisibleSmudge.h"
#include "gui/CanvasView.h"
#include "gui/Theme.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>

namespace gui {
namespace {
struct CropRatio { const char* name; int width, height; };

constexpr CropRatio CropRatios[]{{"Free", 1, 1}, {"1:1", 1, 1}, {"4:3", 4, 3}, {"3:2", 3, 2}, {"16:9", 16, 9}};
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
    CancelCrop();
    m_Document = document;
    m_View = view;
    m_Pixel = {-1, -1};
    m_Compositor.Invalidate();
}

bool CanvasView::Busy() const { return m_Gesture != Gesture::None || !m_Polygon.empty() || HasPaintDraft(); }

void CanvasView::UseTool(Tool tool) {
    EndGesture();
    CancelCrop();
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

core::Rect CanvasView::DisplayBounds() const {
    const auto& layers = m_Document->layers;
    return m_Cropping ? layers.SourceBounds() : layers.CanvasBounds();
}

ImVec2 CanvasView::ImageOrigin() const {
    const auto [x, y, w, h] = DisplayBounds();
    return {m_Center.x + m_View->pan.x - (x + w * 0.5f) * m_View->zoom,
            m_Center.y + m_View->pan.y - (y + h * 0.5f) * m_View->zoom};
}

void CanvasView::BeginCrop() {
    if (!m_Document || m_Cropping) return;
    m_Cropping = true;
    m_ViewBeforeCrop = *m_View;
    m_CropDraft = m_Document->layers.CanvasBounds();
    m_CropRatio = 0;
    Fit();
}

void CanvasView::CancelCrop() {
    if (!m_Cropping) return;
    m_Cropping = false;
    m_CropAnchor.reset();
    *m_View = m_ViewBeforeCrop;
}

void CanvasView::CropControls() {
    auto& d = m_CropDraft;
    const auto source = m_Document->layers.SourceBounds();
    ImGui::TextWrapped("Canvas crop preview. Drag on the canvas or enter dimensions.");
    constexpr float RatioWidth = 95, PairWidth = 170;
    const auto& style = ImGui::GetStyle();
    const float available = ImGui::GetContentRegionAvail().x;
    const float rowWidth = RatioWidth + 2 * PairWidth + 2 * style.ItemSpacing.x + 3 * style.ItemInnerSpacing.x +
        ImGui::CalcTextSize("Ratio").x + ImGui::CalcTextSize("Origin").x + ImGui::CalcTextSize("Size").x;
    const bool singleRow = available >= rowWidth;
    ImGui::SetNextItemWidth(RatioWidth);
    if (ImGui::BeginCombo("Ratio", CropRatios[m_CropRatio].name)) {
        for (int i = 0; i < IM_ARRAYSIZE(CropRatios); ++i)
            if (ImGui::Selectable(CropRatios[i].name, i == m_CropRatio)) m_CropRatio = i;
        ImGui::EndCombo();
    }
    if (singleRow) ImGui::SameLine();
    ImGui::SetNextItemWidth(PairWidth);
    int origin[2]{d.x, d.y};
    ImGui::InputInt2("Origin", origin);
    d.x = std::clamp(origin[0], 0, source.w - 1);
    d.y = std::clamp(origin[1], 0, source.h - 1);
    if (singleRow) ImGui::SameLine();
    ImGui::SetNextItemWidth(PairWidth);
    int size[2]{d.w, d.h};
    ImGui::InputInt2("Size", size);
    const int maxW = source.w - d.x, maxH = source.h - d.y;
    if (m_CropRatio) {
        const auto [ratio, num, den] = CropRatios[m_CropRatio];
        const int minX = std::max(0, d.x - (num - maxW)), minY = std::max(0, d.y - (den - maxH));
        if (maxW < num && source.w >= num) d.x = minX;
        if (maxH < den && source.h >= den) d.y = minY;
        const int limit = std::min((source.w - d.x) / num, (source.h - d.y) / den);
        if (!limit) {
            m_CropRatio = 0;
            d.w = std::clamp(size[0], 1, maxW);
            d.h = std::clamp(size[1], 1, maxH);
        } else {
            const int requested = size[0] == d.w && size[1] != d.h ? size[1] / den : size[0] / num;
            const int units = std::clamp(requested, 1, limit);
            d.w = units * num;
            d.h = units * den;
        }
    } else {
        d.w = std::clamp(size[0], 1, maxW);
        d.h = std::clamp(size[1], 1, maxH);
    }
    const bool editing = ImGui::IsAnyItemActive();
    if (ImGui::Button("Apply crop") || (!editing && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
        if (core::commands::SetCanvasCrop(*m_Document, d)) {
            CancelCrop();
            Fit();
        }
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel crop") || ImGui::IsKeyPressed(ImGuiKey_Escape)) CancelCrop();
}

void CanvasView::HandleCropInput(bool hovered) {
    const auto& io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    if (io.AppFocusLost || !ImGui::IsMousePosValid(&mouse)) {
        m_CropAnchor.reset();
        return;
    }
    const auto origin = ImageOrigin();
    const auto zoom = m_View->zoom;
    const auto source = m_Document->layers.SourceBounds();
    const auto x = (mouse.x - origin.x) / zoom, y = (mouse.y - origin.y) / zoom;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        x >= 0 && x < source.w && y >= 0 && y < source.h)
        m_CropAnchor = std::array{static_cast<int>(x), static_cast<int>(y)};
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_CropAnchor.reset();
    if (!m_CropAnchor || !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) return;

    const auto [ax, ay] = *m_CropAnchor;
    const int bx = static_cast<int>(std::clamp(x, 0.0f, float(source.w - 1)));
    const int by = static_cast<int>(std::clamp(y, 0.0f, float(source.h - 1)));
    if (!m_CropRatio) {
        m_CropDraft = {std::min(ax, bx), std::min(ay, by), std::abs(bx - ax) + 1, std::abs(by - ay) + 1};
        return;
    }
    const auto [ratio, num, den] = CropRatios[m_CropRatio];
    const auto left = bx < ax, up = by < ay;
    const int limit = std::min((left ? ax + 1 : source.w - ax) / num,
        (up ? ay + 1 : source.h - ay) / den);
    if (!limit) return;
    const int units = std::clamp(std::max((std::abs(bx - ax) + 1) / num,
        (std::abs(by - ay) + 1) / den), 1, limit);
    const int w = units * num, h = units * den;
    m_CropDraft = {left ? ax - w + 1 : ax, up ? ay - h + 1 : ay, w, h};
}

void CanvasView::DrawCropPreview(ImDrawList* draw, ImVec2 top, ImVec2 bottom) const {
    const auto zoom = m_View->zoom;
    const auto d = m_CropDraft;
    const ImVec2 a{top.x + d.x * zoom, top.y + d.y * zoom};
    const ImVec2 b{a.x + d.w * zoom, a.y + d.h * zoom};
    constexpr auto Shade = IM_COL32(0, 0, 0, 150);
    draw->AddRectFilled(top, {bottom.x, a.y}, Shade);
    draw->AddRectFilled({top.x, b.y}, bottom, Shade);
    draw->AddRectFilled({top.x, a.y}, {a.x, b.y}, Shade);
    draw->AddRectFilled({b.x, a.y}, {bottom.x, b.y}, Shade);
    draw->AddRect(a, b, IM_COL32_WHITE);
}

void CanvasView::EndGesture(bool cancel) {
    CancelPaintDraft();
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

    if (hovered && !Busy() && io.MouseWheel) ZoomAt(Step(m_View->zoom, io.MouseWheel > 0), mouse);
    const auto origin = ImageOrigin();
    const float zoom = m_View->zoom;
    const ImVec2 pixel{(mouse.x - origin.x) / zoom, (mouse.y - origin.y) / zoom};
    const auto bounds = DisplayBounds();
    const bool inside = pixel.x >= bounds.x && pixel.y >= bounds.y &&
        pixel.x < bounds.x + bounds.w && pixel.y < bounds.y + bounds.h;
    m_Pixel = hovered && inside ? pixel : ImVec2{-1, -1};
    const bool pan = m_Tool == Tool::Hand || ImGui::IsKeyDown(ImGuiKey_Space);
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
        m_SelectionDraft = {x, y, right - x, bottom - y};
    }
    if (!down) EndGesture();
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

void CanvasView::Render(ImVec2 size) {
    if (!m_Document || size.x <= 1 || size.y <= 1) return;
    if (m_Cropping) {
        CropControls();
        size = ImGui::GetContentRegionAvail();
        if (size.x <= 1 || size.y <= 1) return;
    }
    if (m_BlueprintGuides && !m_Cropping && size.x > ImGui::GetFontSize() * 16.0f) {
        RenderBlueprintControls(m_View->blueprint, DisplayBounds());
        size = ImGui::GetContentRegionAvail();
        if (size.x <= 1 || size.y <= 1) return;
    }
    const auto railTop = ImGui::GetCursorScreenPos();
    const ImVec2 railBottom{railTop.x + size.x, railTop.y + size.y};
    const auto gutters = m_BlueprintGuides ? BlueprintRulerGutters() : ImVec2{};
    const bool rulers = m_BlueprintGuides && size.x > gutters.x + 12 && size.y > gutters.y + 12;
    if (rulers) {
        ImGui::SetCursorScreenPos({railTop.x + gutters.x, railTop.y + gutters.y});
        size.x -= gutters.x;
        size.y -= gutters.y;
    }
    const auto top = ImGui::GetCursorScreenPos();
    m_Center = {top.x + size.x * 0.5f, top.y + size.y * 0.5f};
    if (m_View->fit) {
        const float margin = std::min(32.0f, std::min(size.x, size.y) * 0.08f);
        m_View->zoom = std::clamp(std::min((size.x - 2 * margin) / DisplayBounds().w,
            (size.y - 2 * margin) / DisplayBounds().h), ZoomLevels[0], 4.0f);
    }
    ImGui::InvisibleButton("##ImageViewport", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    if (m_Cropping) HandleCropInput(hovered);
    else if (!m_Transform) HandleInput(hovered);
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(top, {top.x + size.x, top.y + size.y}, true);
    DrawImage(draw);
    if (rulers && !m_Cropping)
        DrawBlueprintGuides(*draw, m_View->blueprint, ImageOrigin(), m_View->zoom, DisplayBounds());
    DrawPaintDraft(*draw);
    DrawPaintPreviewNote(*draw);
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
    draw->PopClipRect();
    if (rulers) DrawBlueprintRulers(*draw, railTop, top, railBottom, ImageOrigin(), m_View->zoom, DisplayBounds());
}

} // namespace gui
