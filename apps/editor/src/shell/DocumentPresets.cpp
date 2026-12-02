#include "gui/DocumentPresets.h"
#include "gui/Theme.h"
#include <algorithm>

namespace gui {

int RenderDocumentPresets(int selected, int customWidth, int customHeight) {
    constexpr float CardHeight = 82;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float width = (ImGui::GetContentRegionAvail().x - spacing * (DocumentPresets.size() - 1)) /
        DocumentPresets.size();
    int choice = selected;
    for (int index = 0; index < static_cast<int>(DocumentPresets.size()); ++index) {
        const auto& preset = DocumentPresets[index];
        if (index) ImGui::SameLine(0, spacing);
        ImGui::PushID(index);
        const bool active = index == selected;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
        const auto origin = ImGui::GetCursorScreenPos();
        const std::string label = std::string(preset.label) + "###Preset";
        if (ImGui::Button(label.c_str(), {width, CardHeight})) choice = index;
        if (active) ImGui::PopStyleColor();

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end{origin.x + width, origin.y + CardHeight};
        const auto fill = ImGui::GetColorU32(active ? ImGuiCol_HeaderActive :
            ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
        draw->AddRectFilled({origin.x + 1, origin.y + 1}, {end.x - 1, end.y - 1}, fill, 3);

        const int paperWidth = index == CustomPreset ? std::max(1, customWidth) : preset.width;
        const int paperHeight = index == CustomPreset ? std::max(1, customHeight) : preset.height;
        const auto scale = std::min(43.f / paperWidth, 38.f / paperHeight);
        const float w = std::max(2.0f, paperWidth * scale);
        const float h = std::max(2.0f, paperHeight * scale);
        const ImVec2 a{origin.x + (width - w) * .5f, origin.y + 30 - h * .5f};
        const ImVec2 b{a.x + w, a.y + h};
        draw->AddRectFilled(a, b, active ? IM_COL32(228, 199, 151, 255) : IM_COL32(143, 127, 104, 255), 1);
        if (active) draw->AddRect(origin, end, ImGui::GetColorU32(Gold), 3, 0, 1.4f);
        if (ImGui::IsItemFocused())
            draw->AddRect({origin.x + 2, origin.y + 2}, {end.x - 2, end.y - 2}, ImGui::GetColorU32(ImGuiCol_NavCursor), 3);
        const float labelWidth = ImGui::CalcTextSize(preset.label).x;
        draw->AddText({origin.x + (width - labelWidth) * .5f, end.y - 24}, ImGui::GetColorU32(ImGuiCol_Text), preset.label);
        if (index == CustomPreset) ImGui::SetItemTooltip("Enter your own dimensions and PPI");
        else ImGui::SetItemTooltip("%d × %d px · %d PPI", preset.width, preset.height, preset.ppi);
        ImGui::PopID();
    }
    return choice;
}

} // namespace gui
