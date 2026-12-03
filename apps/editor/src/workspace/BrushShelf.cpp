#include "gui/BrushStudioPanel.h"
#include "gui/NativeAccessibility.h"

#include <algorithm>
#include <array>
#include <tuple>

namespace gui {
namespace {
constexpr std::array StarterIds{"fine-liner", "dry-bristle", "pepper-shader", "soft-blender"};

// Compare the recipe, not the test pad's draft or a transient Smudge sampling
// image. If a user adjusts a canvas brush after applying a preset, it no longer
// appears selected merely because it was the most recent choice.
bool IsCurrent(const core::BrushDefinition& definition, const core::BrushParams& active, bool smudgeVisible) {
    const auto recipe = [](const core::BrushParams& brush) {
        return std::tie(brush.size, brush.hardness, brush.opacity, brush.color, brush.erase,
            brush.tip, brush.flow, brush.spacing, brush.smoothing, brush.pressureSize, brush.pressureOpacity,
            brush.smudge, brush.smudgeStrength, brush.tipTexture, brush.dynamics);
    };
    return recipe(active) == recipe(definition.params) &&
        (!active.smudge || smudgeVisible == definition.smudgeVisible);
}
}

void BrushStudioPanel::RenderShelf(core::BrushParams& active, bool& smudgeVisible, bool& openStudio) {
    if (!ImGui::Begin(ShelfWindowTitle, nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        return;
    }

    std::vector<const core::BrushDefinition*> brushes;
    const auto collect = [&](const auto& definitions) {
        for (const auto& brush : definitions)
            if (m_Favorites.contains(brush.id)) brushes.push_back(&brush);
    };
    collect(core::BuiltinBrushes());
    collect(m_Presets);
    const bool usingFallback = brushes.empty();
    if (usingFallback)
        for (const auto* id : StarterIds)
            if (const auto* brush = core::FindBuiltinBrush(id)) brushes.push_back(brush);

    // Keep the affordance visible even when the strip is scrolled. With a low
    // dock or elevated text scale, names remain usable without thumbnails.
    const auto labelHeight = ImGui::GetTextLineHeight();
    const auto controlsWidth = std::max(ImGui::CalcTextSize("Starter brushes").x,
        ImGui::CalcTextSize("Brush Studio...").x + ImGui::GetStyle().FramePadding.x * 2);
    const float availableHeight = ImGui::GetContentRegionAvail().y;
    if (ImGui::BeginChild("##ShelfControls", {controlsWidth, 0}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (availableHeight >= labelHeight + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y)
            ImGui::TextDisabled("%s", usingFallback ? "Starter brushes" : "Favourites");
        if (AccessibleButton("Brush Studio...", {controlsWidth, 0}, "Open Brush Studio from the brush shelf")) {
            if (openStudio) ImGui::SetWindowFocus(WindowTitle);
            openStudio = true;
        }
        ImGui::SetItemTooltip("Choose favourites in Brush Studio to pin them here.");
    }
    ImGui::EndChild();
    ImGui::SameLine();

    if (ImGui::BeginChild("##ShelfCards", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
        constexpr float Insets = 8.f;
        constexpr float Aspect = static_cast<float>(ThumbnailWidth) / ThumbnailHeight;
        const float cardHeight = std::clamp(availableHeight - ImGui::GetStyle().ScrollbarSize - 2.0f,
            ImGui::GetFrameHeight(), ImGui::GetFrameHeight() + 27.0f);
        const float cardWidth = std::clamp(ImGui::CalcTextSize("Visible-Layer Blend").x + Insets * 2, 118.f, 230.f);
        for (std::size_t i = 0; i < brushes.size(); ++i) {
            const auto& brush = *brushes[i];
            if (i) ImGui::SameLine();
            ImGui::PushID(brush.id.c_str());
            const ImVec2 size{cardWidth, cardHeight};
            const bool visible = ImGui::IsRectVisible(size);
            const bool clicked = ImGui::InvisibleButton("##Brush", size, ImGuiButtonFlags_EnableNav);
            if (!visible) {
                ImGui::PopID();
                continue;
            }

            const bool selected = IsCurrent(brush, active, smudgeVisible);
            if (NativeAccessibleItem(brush.name, AccessibleRole::Button, true, selected) || clicked) {
                Pick(brush);
                Apply(active, smudgeVisible);
            }
            const bool highlighted = selected || clicked;
            const auto at = ImGui::GetItemRectMin();
            const auto end = ImGui::GetItemRectMax();
            auto* draw = ImGui::GetWindowDrawList();
            const auto round = ImGui::GetStyle().FrameRounding;
            draw->AddRectFilled(at, end, ImGui::GetColorU32(highlighted ? ImGuiCol_ButtonActive :
                ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Button), round);
            if (highlighted || ImGui::IsItemFocused())
                draw->AddRect(at, end, ImGui::GetColorU32(ImGuiCol_NavCursor), round, 2.0f);

            draw->PushClipRect({at.x + Insets, at.y + 2}, {end.x - Insets, end.y - 2}, true);
            draw->AddText({at.x + Insets, at.y + 5}, ImGui::GetColorU32(ImGuiCol_Text), brush.name.c_str());
            const auto imageY = at.y + labelHeight + 7.f;
            const auto imageHeight = std::min((cardWidth - Insets * 2) / Aspect, end.y - imageY - 4.f);
            if (imageHeight >= 6.f)
                if (const auto view = Thumbnail(brush))
                    draw->AddImage(static_cast<ImTextureID>(view.UiId()), {at.x + Insets, imageY},
                        {at.x + Insets + imageHeight * Aspect, imageY + imageHeight});
            draw->PopClipRect();
            ImGui::SetItemTooltip("%s | %s\nUse this brush on the canvas.", brush.name.c_str(), brush.family.c_str());
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}
} // namespace gui
