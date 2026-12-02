#include "gui/Workspace.h"
#include "gui/BrandAssets.h"
#include "gui/Theme.h"
#include <algorithm>

namespace gui {
namespace {
Icon ToolIcon(Tool tool) {
    switch (tool) {
    case Tool::Move: return Icon::Move;
    case Tool::Marquee: return Icon::Marquee;
    case Tool::Lasso: return Icon::Lasso;
    case Tool::Brush: return Icon::Brush;
    case Tool::Eraser: return Icon::Eraser;
    case Tool::Eyedropper: return Icon::Eyedropper;
    case Tool::Hand: return Icon::Hand;
    case Tool::Zoom: return Icon::Zoom;
    }
    return Icon::Brush;
}
}

void Workspace::RenderToolbar() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7, 10});
    const bool visible = ImGui::Begin("Tools", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
    if (visible) {
        const float width = ImGui::GetContentRegionAvail().x;
        for (const auto& tool : Tools) {
            ImGui::PushID(static_cast<int>(tool.tool));
            const bool selected = m_Canvas.ActiveTool() == tool.tool;
            if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
            if (ImGui::Button("##Tool", {width, 40})) m_Tool = tool.tool;
            if (selected) ImGui::PopStyleColor();
            const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const auto color = ImGui::GetColorU32(selected ? Gold : ImGui::GetStyleColorVec4(ImGuiCol_Text));
            m_Brand.DrawItemIcon(ToolIcon(tool.tool), 30, color);
            if (selected) ImGui::GetWindowDrawList()->AddLine({lo.x + 1, lo.y + 4}, {lo.x + 1, hi.y - 4}, color, 2);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s (%s)", tool.name, ImGui::GetKeyName(tool.key));
            ImGui::PopID();
        }
        ImGui::Separator();
        auto& color = m_Canvas.Brush().color;
        if (ImGui::ColorButton("Foreground color##Ink", ImVec4(color[0], color[1], color[2], color[3]),
            ImGuiColorEditFlags_AlphaPreviewHalf, {width, 30}))
            ImGui::OpenPopup("Foreground color");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Foreground color");
        const float half = (width - ImGui::GetStyle().ItemSpacing.x) * .5f;
        if (ImGui::Button("##SwapColors", {half, 24})) std::swap(color, m_BackgroundInk);
        m_Brand.DrawItemIcon(Icon::SwapColor, 21, ImGui::GetColorU32(Muted));
        ImGui::SetItemTooltip("Swap foreground and background colors");
        ImGui::SameLine();
        if (ImGui::Button("##ResetColors", {half, 24})) {
            color = core::BrushParams{}.color;
            m_BackgroundInk = {1, 1, 1, 1};
        }
        m_Brand.DrawItemIcon(Icon::ResetColor, 21, ImGui::GetColorU32(Muted));
        ImGui::SetItemTooltip("Reset foreground and background colors");
        if (ImGui::BeginPopup("Foreground color")) {
            ImGui::ColorPicker4("##InkPicker", color.data(), ImGuiColorEditFlags_AlphaBar);
            ImGui::EndPopup();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void Workspace::RenderOptions() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12, 7});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
    ImGui::BeginChild("##ToolOptions", {0, 42}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    const auto tool = m_Canvas.ActiveTool();
    for (const auto& info : Tools) {
        if (tool != info.tool) continue;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Gold, "%s", info.name);
        break;
    }

    if (tool == Tool::Brush || tool == Tool::Eraser) {
        auto& brush = m_Canvas.Brush();
        ImGui::SameLine(112);
        ImGui::SetNextItemWidth(105);
        ImGui::DragFloat("Size", &brush.size, 1, 1, 500, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85);
        float hardness = brush.hardness * 100.0f;
        if (ImGui::DragFloat("Hardness", &hardness, 1, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
            brush.hardness = hardness / 100.0f;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85);
        float opacity = brush.opacity * 100.0f;
        if (ImGui::DragFloat("Opacity", &opacity, 1, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
            brush.opacity = opacity / 100.0f;
    } else if (tool == Tool::Marquee || tool == Tool::Lasso) {
        ImGui::SameLine(112);
        auto& alternative = tool == Tool::Marquee ? m_Canvas.EllipseSelection() : m_Canvas.PolygonSelection();
        int shape = alternative ? 1 : 0;
        ImGui::SetNextItemWidth(106);
        if (ImGui::Combo("##SelectionShape", &shape,
            tool == Tool::Marquee ? "Rectangle\0Ellipse\0" : "Freehand\0Polygon\0")) {
            m_Canvas.EndGesture(true);
            alternative = shape == 1;
        }
        if (alternative && tool == Tool::Lasso)
            ImGui::SetItemTooltip("Click vertices. Double-click or press Enter to finish; Escape cancels.");
        ImGui::SameLine();
        auto mode = static_cast<int>(m_Canvas.SelectionMode());
        ImGui::SetNextItemWidth(96);
        if (ImGui::Combo("##SelectionMode", &mode, core::commands::SelectionModeNames,
                         IM_ARRAYSIZE(core::commands::SelectionModeNames)))
            m_Canvas.SelectionMode() = static_cast<core::commands::SelectionMode>(mode);
        ImGui::SetItemTooltip("Selection mode. Shift: add; Alt: subtract; Shift+Alt: intersect.");
        ImGui::SameLine();
        ImGui::BeginDisabled(!Enabled(Action::Deselect));
        if (ImGui::Button("Deselect")) Queue(Action::Deselect);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!Enabled(Action::AddMask) || !Enabled(Action::Deselect));
        if (ImGui::Button("Make mask")) Queue(Action::AddMask);
        ImGui::EndDisabled();
    } else if (tool == Tool::Move) {
        if (const auto* doc = Active(); doc && doc->layers.Selected()) {
            const auto& props = doc->layers.Selected()->props;
            ImGui::SameLine(112);
            ImGui::TextDisabled("X %d px     Y %d px", props.x, props.y);
        }
    } else if (tool == Tool::Zoom) {
        ImGui::SameLine(112);
        ImGui::BeginDisabled(!Active());
        if (ImGui::Button("−")) Queue(Action::ZoomOut);
        ImGui::SameLine();
        if (ImGui::Button("+")) Queue(Action::ZoomIn);
        ImGui::EndDisabled();
    }

    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - 181.0f));
    ImGui::BeginDisabled(!Active());
    if (ImGui::Button("Fit", {50, 0})) Queue(Action::Fit);
    ImGui::SameLine();
    if (ImGui::Button("100%", {52, 0})) Queue(Action::Actual);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(m_Focus ? "Docks" : "Focus", {55, 0})) Queue(Action::Focus);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace gui
