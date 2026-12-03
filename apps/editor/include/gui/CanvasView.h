#pragma once

#include "core/BrushEngine.h"
#include "core/BrushPath.h"
#include "core/Gradient.h"
#include "render2d/Compositor.h"
#include "core/DocumentCommands.h"
#include "imgui.h"
#include "gui/BlueprintGuides.h"
#include "gui/CanvasProjection.h"
#include <memory>
#include <optional>
#include <utility>

namespace gui {

enum class Tool { Move, Marquee, Lasso, Brush, Eraser, Eyedropper, Hand, Zoom, Gradient, BrushPath, Smudge, Vector };

struct ToolInfo {
    Tool tool;
    const char* name;
    ImGuiKey key;
};

inline constexpr ToolInfo Tools[] = {
    {Tool::Move, "Move", ImGuiKey_V}, {Tool::Marquee, "Marquee", ImGuiKey_M}, {Tool::Lasso, "Lasso", ImGuiKey_L},
    {Tool::Brush, "Brush", ImGuiKey_B}, {Tool::Eraser, "Eraser", ImGuiKey_E},
    {Tool::Eyedropper, "Eyedropper", ImGuiKey_I}, {Tool::Hand, "Hand", ImGuiKey_H},
    {Tool::Zoom, "Zoom", ImGuiKey_Z}, {Tool::Gradient, "Gradient", ImGuiKey_G},
    {Tool::BrushPath, "Brush path", ImGuiKey_P}, {Tool::Smudge, "Smudge", ImGuiKey_S}, {Tool::Vector, "Vector", ImGuiKey_A},
};

struct ViewState {
    float zoom = 1.0f;
    ImVec2 pan{};
    bool fit = true;
    BlueprintGuideState blueprint;
    CanvasOrientation orientation;
};

class CanvasView {
public:
    bool Init() { return m_Compositor.Init(); }
    void Bind(core::Document* document, ViewState* view);
    void Render(ImVec2 size);
    void EndGesture(bool cancel = false);
    void SetBlueprintGuides(bool enabled) { m_BlueprintGuides = enabled; }
    void SetPenPressure(std::optional<float> pressure) { m_PenPressure = pressure; }
    bool Busy() const;
    bool Cropping() const { return m_Cropping; }
    bool HasPaintDraft() const { return m_PaintDraft.has_value(); }
    void CancelPaintDraft() { m_PaintDraft.reset(); m_ApplyPaintDraft = false; }
    void RenderVectorControls();
    void RequestPaintDraft() { m_ApplyPaintDraft = true; }
    bool TakePaintDraftRequest() { return std::exchange(m_ApplyPaintDraft, false); }
    bool ApplyPaintDraft();
    core::commands::GradientKind& GradientMode() { return m_GradientMode; }
    void SetGradientEnd(const std::array<float, 4>& color) { m_GradientEnd = color; }
    std::array<float, 2>& PathPressures() { return m_PathPressures; }
    void BeginCrop();
    void CancelCrop();
    void SetTransformPreview(std::optional<render2d::LayerTransformPreview> preview) { m_Transform = preview; }
    bool Transforming() const { return m_Transform.has_value(); }
    void UseTool(Tool tool);
    Tool ActiveTool() const { return m_Tool; }
    void Fit();
    void Actual();
    void ZoomStep(bool in);
    bool CanNavigate() const;
    bool Mirrored() const { return m_View && m_View->orientation.Mirrored(); }
    float Rotation() const { return m_View ? m_View->orientation.Degrees() : 0.0f; }
    void ToggleMirror();
    void SetRotation(float degrees);
    void ResetOrientation();
    core::Rect VisibleDocumentBounds() const;
    core::Rect NavigationSourceBounds() const;
    std::array<ImVec2, 4> ViewportFootprint() const;
    void CenterDocumentPoint(ImVec2 pixel);
    gfx::TextureView NavigationTexture() const { return m_NavigationTexture; }
    float Zoom() const { return m_View ? m_View->zoom : 1.0f; }
    ImVec2 Pixel() const { return m_Pixel; }
    core::BrushParams& Brush() { return m_Brush; }
    bool& SampleVisibleSmudge() { return m_SampleVisibleSmudge; }
    bool SmudgeCaptureFailed() const { return m_SmudgeCaptureFailed; }
    render2d::Compositor& Composite() { return m_Compositor; }
    bool& ShowGrid() { return m_ShowGrid; }
    core::commands::SelectionMode& SelectionMode() { return m_SelectionMode; }
    bool& EllipseSelection() { return m_Ellipse; }
    bool& PolygonSelection() { return m_PolygonTool; }

private:
    enum class Gesture { None, Paint, Move, Marquee, Lasso, Pan, Zoom };
    ImVec2 ImageOrigin() const;
    CanvasProjection Projection() const;
    bool Oriented() const { return m_View && !m_View->orientation.IsIdentity(); }
    ImVec2 ToScreen(ImVec2 pixel) const;
    ImVec2 ToDocument(ImVec2 point) const;
    void SetOrientation(CanvasOrientation orientation);
    core::Rect DisplayBounds() const;
    void CropControls();
    void HandleCropInput(bool hovered);
    void DrawCropPreview(ImDrawList* draw, ImVec2 top, ImVec2 bottom) const;
    void HandleInput(bool hovered);
    bool HandlePaintDraftInput(bool hovered, bool inside, ImVec2 pixel);
    void DrawPaintDraft(ImDrawList& draw) const;
    gfx::TextureView PaintDraftTexture();
    void DrawPaintPreviewNote(ImDrawList& draw) const;
    core::commands::Gradient DraftGradient() const;
    core::commands::BrushPath DraftPath() const;
    static float SteppedZoom(float current, bool in);
    void ZoomAt(float zoom, ImVec2 anchor);
    void DrawImage(ImDrawList* draw);
    void DrawBrushCursor(ImDrawList* draw, bool hovered) const;
    void Sample(int x, int y);

    bool HandleVectorInput(bool hovered, bool inside, ImVec2 pixel);
    void DrawVectorOverlay(ImDrawList& draw) const;
    void ResetVectorInteraction();
    bool AppendVector(core::VectorShape shape);
    void FinishVectorPen(bool closed);
    bool CommitVectorShape(core::VectorShape shape, const char* label);
    enum class VectorMode { Pen, Object, Node, Rectangle, Ellipse };
    struct VectorState {
        VectorMode mode = VectorMode::Pen;
        std::uint64_t layer = 0;
        std::shared_ptr<const core::VectorArtwork> source;
        int selected = -1, contour = -1, node = -1, handle = 0;
        core::VectorContour pen;
        bool penDown = false, shapeDown = false, dragging = false;
        core::VectorPoint start{}, now{};
        core::VectorShape preview;
        std::array<float,4> fill{.31f,.60f,.85f,1}, stroke{.07f,.10f,.15f,1};
        float width = 2, scaleX = 1, scaleY = 1, degrees = 0;
        const char* error = nullptr;
    };
    VectorState m_Vector;

    core::Document* m_Document = nullptr;
    ViewState* m_View = nullptr;
    render2d::Compositor m_Compositor;
    std::optional<render2d::LayerTransformPreview> m_Transform;
    struct PaintDraft {
        std::array<std::array<float, 2>, 4> points{};
        std::uint64_t layer = 0;
        int handle = -1;
        bool mask = false;
        bool forming = true;
    };
    struct PaintPreviewParameters {
        Tool tool;
        std::array<std::array<float, 2>, 4> points;
        std::array<float, 4> color, endColor;
        core::commands::GradientKind gradient;
        std::array<float, 2> pressures;
        std::array<float, 5> brushDynamics; // Size, hardness, opacity, flow, spacing.
        core::BrushTip tip;
        std::shared_ptr<const core::BrushTipTexture> tipTexture;
        bool pressureSize, pressureOpacity;
        core::BrushDynamics dynamics;
        bool operator==(const PaintPreviewParameters&) const = default;
    };
    struct PaintPreview {
        std::unique_ptr<core::Document> stage;
        core::RasterSnapshot base;
        std::weak_ptr<const int> rasterLifetime;
        std::unique_ptr<render2d::Compositor> compositor;
        std::optional<PaintPreviewParameters> attempted;
        core::Rect selection;
        std::shared_ptr<const core::Bytes> selectionPixels;
        std::uint64_t revision = 0, selectionRevision = 0;
        gfx::TextureView texture;
        double nextUpdate = 0;
        int lastDrawFrame = -1, tileEdge = 0;
        bool dragging = false;
        const char* notice = nullptr;
    };
    std::optional<PaintDraft> m_PaintDraft;
    std::optional<PaintPreview> m_PaintPreview;
    bool m_ApplyPaintDraft = false;
    core::commands::GradientKind m_GradientMode = core::commands::GradientKind::Linear;
    std::array<float, 4> m_GradientEnd{1, 1, 1, 1};
    std::array<float, 2> m_PathPressures{.45f, .35f};
    core::BrushEngine m_Paint;
    core::BrushParams m_Brush;
    bool m_SampleVisibleSmudge = false;
    bool m_SmudgeCaptureFailed = false;
    std::optional<float> m_PenPressure, m_StrokePressure;
    Tool m_Tool = Tool::Brush;
    Gesture m_Gesture = Gesture::None;
    ImVec2 m_Center{}, m_Pixel{-1, -1};
    ImVec2 m_ViewportTop{}, m_ViewportBottom{};
    gfx::TextureView m_NavigationTexture;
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
    bool m_BlueprintGuides = false;
};

} // namespace gui
