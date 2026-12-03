#include "gui/NavigatorPanel.h"
#include "gui/CanvasView.h"
#include "gui/NativeAccessibility.h"
#include "gui/Theme.h"

namespace gui {
namespace {

void DrawPaper(ImDrawList& draw, ImVec2 min, ImVec2 max) {
    constexpr float cell = 8.0f;
    draw.AddRectFilled(min, max, IM_COL32(211, 208, 201, 255));
    for (int y = 0; min.y + y * cell < max.y; ++y) {
        for (int x = y % 2; min.x + x * cell < max.x; x += 2) {
            const ImVec2 a{min.x + x * cell, min.y + y * cell};
            const ImVec2 b{std::min(a.x + cell, max.x), std::min(a.y + cell, max.y)};
            draw.AddRectFilled(a, b, IM_COL32(173, 170, 164, 255));
        }
    }
}

} // namespace

void NavigatorPanel::Render(bool& open, CanvasView& canvas) {
    if (!open) return;
    ImGui::SetNextWindowSize({282, 282}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({145, 130}, {FLT_MAX, FLT_MAX});
    if (!ImGui::Begin(WindowTitle, &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const auto bounds = canvas.VisibleDocumentBounds();
    const auto source = canvas.NavigationSourceBounds();
    const auto texture = canvas.NavigationTexture();
    if (bounds.Empty() || source.Empty()) {
        ImGui::TextWrapped("Open a document to navigate the canvas.");
        ImGui::End();
        return;
    }
    if (!texture) {
        ImGui::TextWrapped("No canvas preview is available.");
        ImGui::End();
        return;
    }

    const bool canNavigate = canvas.CanNavigate();
    ImGui::TextDisabled("%d x %d px  ·  %.0f%%", bounds.w, bounds.h, canvas.Zoom() * 100);
    ImGui::SetItemTooltip(canNavigate ? "Click or drag to pan. Use Tab, then Enter, to center."
                                    : "Finish the active operation before panning.");
    const auto natural = ImGui::GetContentRegionAvail();
    const auto origin = ImGui::GetCursorScreenPos();
    const ImVec2 room{std::min(natural.x, 384.0f), std::min(natural.y, 280.0f)};
    const auto map = navigator::Fit(bounds, {origin.x + std::max(0.0f, natural.x - room.x) * .5f, origin.y}, room);
    if (map.Valid() && map.Size().x >= 1 && map.Size().y >= 1) {
        ImGui::SetCursorScreenPos(map.min);
        ImGui::BeginDisabled(!canNavigate);
        const bool pressed = ImGui::InvisibleButton("##Navigate", map.Size(),
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_EnableNav);
        const bool native = NativeAccessibleItem("Center document view", AccessibleRole::Button, canNavigate);
        const bool dragging = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
        const bool focused = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        if (canNavigate) {
            if (dragging) {
                canvas.CenterDocumentPoint(map.DocumentPoint(ImGui::GetIO().MousePos));
            } else if (native || (pressed && focused && ImGui::IsKeyDown(ImGuiKey_Enter))) {
                canvas.CenterDocumentPoint({bounds.x + bounds.w * .5f, bounds.y + bounds.h * .5f});
            }
        }

        auto& draw = *ImGui::GetWindowDrawList();
        DrawPaper(draw, map.min, map.max);
        const auto [uv0, uv1] = navigator::CropUvs(bounds, source);
        draw.AddImage(static_cast<ImTextureID>(texture.UiId()), map.min, map.max, uv0, uv1);
        auto footprint = navigator::ClipFootprint(canvas.ViewportFootprint(), bounds);
        if (footprint.count >= 3) {
            for (int i = 0; i < footprint.count; ++i)
                footprint.points[i] = map.PreviewPoint(footprint.points[i]);
            draw.AddPolyline(footprint.points.data(), footprint.count, IM_COL32(20, 20, 20, 220), ImDrawFlags_Closed, 4.0f);
            draw.AddPolyline(footprint.points.data(), footprint.count, ImGui::GetColorU32(ActiveAccent()), ImDrawFlags_Closed, 2.0f);
        }
        if (focused && canNavigate) {
            draw.AddRect({map.min.x - 2, map.min.y - 2}, {map.max.x + 2, map.max.y + 2},
                ImGui::GetColorU32(ActiveAccent()), 0, 0, 1.0f);
        }
    } else {
        ImGui::TextUnformatted("Enlarge this panel to show the preview.");
    }
    ImGui::End();
}

} // namespace gui
