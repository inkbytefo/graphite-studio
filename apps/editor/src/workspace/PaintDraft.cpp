#include "gui/CanvasView.h"
#include "gui/Theme.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <new>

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

// Clone costs are proportional to the uncropped source and include masks. Count
// hidden layers too: the clone keeps the full stack so groups/blends stay exact.
bool CanPreviewStack(const core::LayerStack& stack) {
    constexpr auto PixelLimit = 4u * 1024u * 1024u;
    constexpr auto RasterBytesLimit = 32u * 1024u * 1024u;
    constexpr auto PassLimit = 192u;
    constexpr int Tile = render2d::Compositor::DefaultTileEdge;
    const auto pixels = std::size_t(stack.Width()) * stack.Height();
    const auto tiles = std::size_t((stack.Width() + Tile - 1) / Tile) * ((stack.Height() + Tile - 1) / Tile);
    // Each layer costs at most its draw, a group/clipping clear, and a clipping merge.
    if (pixels > PixelLimit || tiles * (3 * stack.Count() + 2) > PassLimit) return false;
    std::size_t channels = 0;
    for (int i = 0; i < stack.Count(); ++i) {
        const auto& layer = *stack.At(i);
        channels += layer.image ? 4 : 0;
        channels += layer.mask ? 1 : 0;
    }
    return pixels * channels <= RasterBytesLimit;
}

bool CanPreviewBrush(const core::Layer& layer, const core::commands::BrushPath& path,
                     const core::BrushParams& brush) {
    // The transformed handle polygon bounds curve length (de Casteljau).
    constexpr auto WorkLimit = 12'000'000.0;
    const auto& props = layer.props;
    const auto map = core::CanvasToLayer(props.x, props.y, props.affine);
    const float size = std::clamp(brush.size, 1.0f, 500.0f);
    const float spacing = std::max(.25f, size * std::clamp(brush.spacing, core::BrushMinSpacing, core::BrushMaxSpacing));
    // Taper may reach full pressure between the endpoints.
    const double stampWidth = size + 2.0;
    double length = 0;
    for (std::size_t i = 1; i < path.points.size(); ++i) {
        const auto a = map.Map(path.points[i - 1][0], path.points[i - 1][1]);
        const auto b = map.Map(path.points[i][0], path.points[i][1]);
        length += Length(a, b);
    }
    return (1 + std::ceil(length / spacing)) * stampWidth * stampWidth <= WorkLimit;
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
        brush.smudge = false;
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

gfx::TextureView CanvasView::PaintDraftTexture() {
    const auto frame = ImGui::GetFrameCount();
    if (!m_PaintDraft || m_Cropping || m_Transform) {
        // Do not release any textures still referenced by this frame's ImGui draw list.
        if (m_PaintPreview && m_PaintPreview->lastDrawFrame != frame) m_PaintPreview.reset();
        return {};
    }

    const auto& stack = m_Document->layers;
    const auto* layer = stack.Selected();
    if (!layer || layer->id != m_PaintDraft->layer || stack.EditingMask() != m_PaintDraft->mask ||
        !core::commands::CanPaint(*m_Document))
        return {};
    if (!m_PaintPreview) m_PaintPreview.emplace();
    auto& preview = *m_PaintPreview;
    const auto currentTexture = [&] {
        if (preview.texture) preview.lastDrawFrame = frame;
        return preview.texture;
    };
    const bool gradient = m_Tool == Tool::Gradient;
    const auto gradientSpec = DraftGradient();
    const auto pathSpec = DraftPath();
    using namespace core::commands;
    const bool emptyCurve = std::ranges::all_of(pathSpec.points,
        [&](const auto& p) { return p == pathSpec.points.front(); });
    if ((gradient && !ValidGradient(gradientSpec)) || (!gradient && emptyCurve)) {
        preview.texture = {};
        preview.attempted.reset();
        preview.notice = nullptr;
        return {};
    }

    const bool baseChanged = preview.revision != stack.Revision() ||
        preview.selectionRevision != stack.SelectionRevision() || preview.selection != m_Document->selection ||
        preview.selectionPixels != m_Document->selectionPixels;
    if (baseChanged) {
        preview.texture = {};
        preview.attempted.reset();
    }

    const auto& brush = m_Brush;
    const PaintPreviewParameters parameters{m_Tool, m_PaintDraft->points, brush.color, m_GradientEnd, m_GradientMode,
        m_PathPressures, {brush.size, brush.hardness, brush.opacity, brush.flow, brush.spacing},
        brush.tip, brush.pressureSize, brush.pressureOpacity};
    const bool dragging = m_PaintDraft->handle >= 0;
    const bool released = preview.dragging && !dragging;
    preview.dragging = dragging;
    if (preview.attempted == parameters) return currentTexture();

    const auto now = ImGui::GetTime();
    constexpr double MinimumRefreshSeconds = 0.08;
    if (!baseChanged && !released && preview.lastUpdate >= 0 && now - preview.lastUpdate < MinimumRefreshSeconds)
        return currentTexture();
    preview.attempted = parameters;
    preview.lastUpdate = now;
    preview.texture = {};
    preview.notice = nullptr;
    // Remember the source key even when limits reject this update. Avoid repeatedly
    // trying to clone an unsupported document if the drag has not changed.
    preview.revision = stack.Revision();
    preview.selectionRevision = stack.SelectionRevision();
    preview.selection = m_Document->selection;
    preview.selectionPixels = m_Document->selectionPixels;
    if (baseChanged) preview.base.reset();

    if (!CanPreviewStack(stack)) {
        preview.notice = "Live image preview limited on this canvas. Guides only; Apply still works.";
        return {};
    }
    if (!gradient && !CanPreviewBrush(*layer, pathSpec, brush)) {
        preview.notice = "This stroke is too costly for live image preview. Guides only.";
        return {};
    }
    try {
        if (!preview.compositor) {
            auto compositor = std::make_unique<render2d::Compositor>(64u * 1024u * 1024u);
            if (!compositor->Init()) {
                preview.notice = "Could not initialize live image preview. Guides only.";
                return {};
            }
            preview.compositor = std::move(compositor);
        }
        if (!preview.stage) {
            // Use the normal paint commands and compositor on an isolated editing
            // document. No temporary changes are ever made to m_Document.
            preview.stage = core::Document::Create("Paint preview", stack.Width(), stack.Height(), {0, 0, 0, 0});
            if (!preview.stage) {
                preview.notice = "Could not create live image preview. Guides only.";
                return {};
            }
            // Discard Create's initial history, then disable history in the preview.
            preview.stage->history = {};
            preview.stage->history.Suspend();
        }
        if (!preview.base) preview.base = stack.Capture();
        preview.stage->layers.Restore(*preview.base);
        preview.stage->selection = preview.selection;
        preview.stage->selectionPixels = preview.selectionPixels;

        bool painted = false;
        if (gradient) painted = ApplyGradient(*preview.stage, gradientSpec);
        else {
            auto copy = brush;
            copy.erase = false;
            copy.smudge = false;
            painted = ApplyBrushPath(*preview.stage, pathSpec, copy);
        }
        if (!painted) {
            preview.notice = "The current settings could not be previewed. Guides only.";
            return {};
        }
        preview.texture = preview.compositor->Render(preview.stage->layers);
        if (!preview.texture) preview.notice = "Could not render the live image preview. Guides only.";
    } catch (const std::bad_alloc&) {
        preview.stage.reset();
        preview.base.reset();
        preview.notice = "Not enough memory for the live image preview. Guides only.";
    } catch (const std::exception&) {
        preview.stage.reset();
        preview.base.reset();
        preview.notice = "Could not prepare the live image preview. Guides only.";
    }
    return currentTexture();
}

void CanvasView::DrawPaintPreviewNote(ImDrawList& draw) const {
    if (!m_PaintDraft || !m_PaintPreview || !m_PaintPreview->notice) return;
    const auto* text = m_PaintPreview->notice;
    const auto near = draw.GetClipRectMin();
    const ImVec2 point{near.x + 15, near.y + 13};
    const auto width = std::max(100.0f, draw.GetClipRectMax().x - point.x - 12);
    const auto size = ImGui::CalcTextSize(text, nullptr, false, width);
    draw.AddRectFilled({point.x - 6, point.y - 4}, {point.x + size.x + 6, point.y + size.y + 4},
        IM_COL32(21, 18, 13, 234), 3);
    draw.AddText(nullptr, 0, point, ImGui::GetColorU32(Gold), text, nullptr, width);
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
