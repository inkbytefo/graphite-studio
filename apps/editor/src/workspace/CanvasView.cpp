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
    m_ViewportTop = m_ViewportBottom = {};
    m_NavigationTexture = {};
    m_Compositor.Invalidate();
}

bool CanvasView::Busy() const { return m_Gesture != Gesture::None || !m_Polygon.empty() || HasPaintDraft() || m_Vector.dragging || m_Vector.penDown || m_Vector.shapeDown; }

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
    m_View->pan = PanForZoom(m_View->pan, m_View->zoom, zoom,
        {anchor.x - m_Center.x, anchor.y - m_Center.y});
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

bool CanvasView::CanNavigate() const {
    return m_View && !Busy() && !m_Cropping && !m_Transform;
}

void CanvasView::SetOrientation(CanvasOrientation orientation) {
    if (!CanNavigate()) return;
    const auto documentPan = m_View->orientation.Inverse(m_View->pan);
    m_View->pan = orientation.Apply(documentPan);
    m_View->orientation = orientation;
}

void CanvasView::ToggleMirror() { SetOrientation({Rotation(), !Mirrored()}); }
void CanvasView::SetRotation(float degrees) { SetOrientation({degrees, Mirrored()}); }
void CanvasView::ResetOrientation() { SetOrientation({}); }

CanvasProjection CanvasView::Projection() const {
    const auto [x, y, w, h] = DisplayBounds();
    return {m_View->orientation, {x + w * .5f, y + h * .5f},
        {m_Center.x + m_View->pan.x, m_Center.y + m_View->pan.y}, m_View->zoom};
}

ImVec2 CanvasView::ToScreen(ImVec2 pixel) const {
    if (Oriented()) return Projection().ToScreen(pixel);
    const auto origin = ImageOrigin();
    return {origin.x + pixel.x * m_View->zoom, origin.y + pixel.y * m_View->zoom};
}

ImVec2 CanvasView::ToDocument(ImVec2 point) const {
    if (Oriented()) return Projection().ToDocument(point);
    const auto origin = ImageOrigin();
    return {(point.x - origin.x) / m_View->zoom, (point.y - origin.y) / m_View->zoom};
}

core::Rect CanvasView::VisibleDocumentBounds() const {
    return m_Document ? DisplayBounds() : core::Rect{};
}

core::Rect CanvasView::NavigationSourceBounds() const {
    return m_Document ? m_Document->layers.SourceBounds() : core::Rect{};
}

std::array<ImVec2, 4> CanvasView::ViewportFootprint() const {
    if (!m_View) return {};
    const auto a = m_ViewportTop, b = m_ViewportBottom;
    return {ToDocument(a), ToDocument({b.x, a.y}), ToDocument(b), ToDocument({a.x, b.y})};
}

void CanvasView::CenterDocumentPoint(ImVec2 pixel) {
    if (!CanNavigate()) return;
    const auto screen = ToScreen(pixel);
    m_View->pan.x += m_Center.x - screen.x;
    m_View->pan.y += m_Center.y - screen.y;
    m_View->fit = false;
}

void CanvasView::Render(ImVec2 size) {
    m_NavigationTexture = {};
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
    const bool rulers = m_BlueprintGuides && !Oriented() && size.x > gutters.x + 12 && size.y > gutters.y + 12;
    if (rulers) {
        ImGui::SetCursorScreenPos({railTop.x + gutters.x, railTop.y + gutters.y});
        size.x -= gutters.x;
        size.y -= gutters.y;
    }
    const auto top = ImGui::GetCursorScreenPos();
    m_ViewportTop = top;
    m_ViewportBottom = {top.x + size.x, top.y + size.y};
    m_Center = {top.x + size.x * 0.5f, top.y + size.y * 0.5f};
    if (m_View->fit) {
        const float margin = std::min(32.0f, std::min(size.x, size.y) * 0.08f);
        const auto bounds = DisplayBounds();
        const auto extent = m_View->orientation.Extent(static_cast<float>(bounds.w), static_cast<float>(bounds.h));
        m_View->zoom = std::clamp(std::min((size.x - 2 * margin) / extent.x,
            (size.y - 2 * margin) / extent.y), ZoomLevels[0], 4.0f);
    }
    ImGui::InvisibleButton("##ImageViewport", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    if (m_Cropping) HandleCropInput(hovered);
    else if (!m_Transform) HandleInput(hovered);
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(top, {top.x + size.x, top.y + size.y}, true);
    DrawImage(draw);
    if (m_BlueprintGuides && !m_Cropping) {
        if (Oriented())
            DrawBlueprintGuidesProjected(*draw, m_View->blueprint, DisplayBounds(), [this](ImVec2 pixel) { return ToScreen(pixel); });
        else if (rulers)
            DrawBlueprintGuides(*draw, m_View->blueprint, ImageOrigin(), m_View->zoom, DisplayBounds());
    }
    DrawPaintDraft(*draw);
    if (m_Tool == Tool::Vector && !m_Cropping && !m_Transform) DrawVectorOverlay(*draw);
    DrawPaintPreviewNote(*draw);
    DrawBrushCursor(draw, hovered);
    draw->PopClipRect();
    if (rulers) DrawBlueprintRulers(*draw, railTop, top, railBottom, ImageOrigin(), m_View->zoom, DisplayBounds());
}

} // namespace gui
