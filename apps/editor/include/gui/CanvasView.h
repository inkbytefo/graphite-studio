#pragma once

#include "core/BrushEngine.h"
#include "render2d/Compositor.h"
#include "core/DocumentCommands.h"
#include "imgui.h"
#include <optional>

namespace gui {

enum class Tool { Move, Marquee, Lasso, Brush, Eraser, Eyedropper, Hand, Zoom };

struct ToolInfo {
    Tool tool;
    const char* name;
    ImGuiKey key;
};

inline constexpr ToolInfo Tools[] = {
    {Tool::Move, "Move", ImGuiKey_V}, {Tool::Marquee, "Marquee", ImGuiKey_M}, {Tool::Lasso, "Lasso", ImGuiKey_L},
    {Tool::Brush, "Brush", ImGuiKey_B}, {Tool::Eraser, "Eraser", ImGuiKey_E},
    {Tool::Eyedropper, "Eyedropper", ImGuiKey_I}, {Tool::Hand, "Hand", ImGuiKey_H},
    {Tool::Zoom, "Zoom", ImGuiKey_Z},
};

struct ViewState {
    float zoom = 1.0f;
    ImVec2 pan{};
    bool fit = true;
};

class CanvasView {
public:
    bool Init() { return m_Compositor.Init(); }
    void Bind(core::Document* document, ViewState* view);
    void Render(ImVec2 size);
    void EndGesture(bool cancel = false);
    void SetPenPressure(std::optional<float> pressure) { m_PenPressure = pressure; }
    bool Busy() const;
    bool Cropping() const { return m_Cropping; }
    void BeginCrop();
    void CancelCrop();
    void SetTransformPreview(std::optional<render2d::LayerTransformPreview> preview) { m_Transform = preview; }
    bool Transforming() const { return m_Transform.has_value(); }
    void UseTool(Tool tool);
    Tool ActiveTool() const { return m_Tool; }
    void Fit();
    void Actual();
    void ZoomStep(bool in);
    float Zoom() const { return m_View ? m_View->zoom : 1.0f; }
    ImVec2 Pixel() const { return m_Pixel; }
    core::BrushParams& Brush() { return m_Brush; }
    render2d::Compositor& Composite() { return m_Compositor; }
    bool& ShowGrid() { return m_ShowGrid; }
    core::commands::SelectionMode& SelectionMode() { return m_SelectionMode; }
    bool& EllipseSelection() { return m_Ellipse; }
    bool& PolygonSelection() { return m_PolygonTool; }

private:
    enum class Gesture { None, Paint, Move, Marquee, Lasso, Pan, Zoom };
    ImVec2 ImageOrigin() const;
    core::Rect DisplayBounds() const;
    void CropControls();
    void HandleCropInput(bool hovered);
    void DrawCropPreview(ImDrawList* draw, ImVec2 top, ImVec2 bottom) const;
    void HandleInput(bool hovered);
    void ZoomAt(float zoom, ImVec2 anchor);
    void DrawImage(ImDrawList* draw);
    void Sample(int x, int y);

    core::Document* m_Document = nullptr;
    ViewState* m_View = nullptr;
    render2d::Compositor m_Compositor;
    std::optional<render2d::LayerTransformPreview> m_Transform;
    core::BrushEngine m_Paint;
    core::BrushParams m_Brush;
    std::optional<float> m_PenPressure, m_StrokePressure;
    Tool m_Tool = Tool::Brush;
    Gesture m_Gesture = Gesture::None;
    ImVec2 m_Center{}, m_Pixel{-1, -1};
    ImVec2 m_DragStart{}, m_DragPan{}, m_PointerStart{};
    int m_MouseButton = 0;
    int m_MoveX = 0, m_MoveY = 0;
    std::uint64_t m_MoveLayer = 0;
    core::Rect m_SelectionDraft;
    core::commands::SelectionMode m_SelectionMode = core::commands::SelectionMode::Replace;
    core::commands::SelectionMode m_SelectionGestureMode = core::commands::SelectionMode::Replace;
    bool m_Ellipse = false, m_PolygonTool = false;
    std::vector<std::array<float, 2>> m_Polygon;
    std::vector<std::array<float, 2>> m_Lasso;
    float m_StartZoom = 1.0f;
    core::Rect m_CropDraft;
    std::optional<std::array<int, 2>> m_CropAnchor;
    ViewState m_ViewBeforeCrop;
    int m_CropRatio = 0;
    bool m_Cropping = false;
    bool m_ShowGrid = true, m_Dragged = false;
};

} // namespace gui
