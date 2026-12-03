#include "gui/CanvasView.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace gui {

namespace {
constexpr float ZoomLevels[]{0.02f, 0.04f, 0.0625f, 0.125f, 0.25f, 0.33333f, 0.5f,
    0.66667f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 32.0f, 64.0f};

} // namespace

float CanvasView::SteppedZoom(float current, bool in) {
    if (in) {
        const auto next = std::upper_bound(std::begin(ZoomLevels), std::end(ZoomLevels), current + 0.0001f);
        return next == std::end(ZoomLevels) ? ZoomLevels[std::size(ZoomLevels) - 1] : *next;
    }
    const auto previous = std::lower_bound(std::begin(ZoomLevels), std::end(ZoomLevels), current - 0.0001f);
    return previous == std::begin(ZoomLevels) ? ZoomLevels[0] : *(previous - 1);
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
    if (m_View) ZoomAt(SteppedZoom(m_View->zoom, in), m_Center);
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
    DrawBrushCursor(draw, hovered);
    draw->PopClipRect();
    if (rulers) DrawBlueprintRulers(*draw, railTop, top, railBottom, ImageOrigin(), m_View->zoom, DisplayBounds());
}

} // namespace gui
