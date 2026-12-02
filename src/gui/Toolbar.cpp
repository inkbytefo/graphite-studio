#include "gui/Workspace.h"
#include "gui/Theme.h"
#include <algorithm>
#include <cfloat>

namespace gui {
namespace {
void DrawToolIcon(Tool tool, ImVec2 center, ImU32 color) {
    auto* draw = ImGui::GetWindowDrawList();
    const auto point = [&](float x, float y) { return ImVec2{center.x + x, center.y + y}; };
    const auto line = [&](float ax, float ay, float bx, float by) {
        draw->AddLine(point(ax, ay), point(bx, by), color, 1.55f);
    };
    switch (tool) {
    case Tool::Move:
        line(-9, 0, 9, 0); line(0, -9, 0, 9);
        line(-9, 0, -5, -4); line(-9, 0, -5, 4);
        line(9, 0, 5, -4); line(9, 0, 5, 4);
        line(0, -9, -4, -5); line(0, -9, 4, -5);
        line(0, 9, -4, 5); line(0, 9, 4, 5);
        break;
    case Tool::Marquee:
        for (float pos = -8; pos < 8; pos += 5) {
            const float end = std::min(8.0f, pos + 3);
            line(pos, -6, end, -6); line(pos, 6, end, 6);
        }
        line(-8, -4, -8, -1); line(-8, 1, -8, 4);
        line(8, -4, 8, -1); line(8, 1, 8, 4);
        break;
    case Tool::Lasso:
        draw->AddEllipse(point(1, -1), {8, 6}, color, -0.3f, 24, 1.5f);
        line(-5, 3, -8, 8);
        break;
    case Tool::Brush:
        draw->AddQuad(point(-1, 3), point(-4, 0), point(5, -8), point(8, -5), color, 1.5f);
        draw->AddTriangleFilled(point(-1, 3), point(-9, 8), point(-5, 1), color);
        break;
    case Tool::Eraser:
        draw->AddQuad(point(-9, 3), point(0, -7), point(8, 0), point(1, 8), color, 1.5f);
        line(-5, -1, 3, 5); line(1, 8, 9, 8);
        break;
    case Tool::Eyedropper:
        line(-8, 8, -5, 7); line(-5, 7, 4, -2); line(-8, 8, -7, 5); line(-7, 5, 2, -4);
        line(0, -5, 5, 0); line(2, -6, 5, -9); line(5, -9, 9, -5); line(9, -5, 6, -2);
        break;
    case Tool::Hand:
        line(-3, -7, -3, 1); line(0, -9, 0, -1); line(3, -8, 3, -1); line(6, -5, 6, 5);
        line(-3, 1, -7, -1); line(-7, -1, -8, 1); line(-8, 1, -3, 8); line(-3, 8, 4, 8); line(4, 8, 6, 5);
        break;
    case Tool::Zoom:
        draw->AddCircle(point(-2, -2), 6.5f, color, 20, 1.6f);
        line(3, 3, 8, 8);
        break;
    }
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
            DrawToolIcon(tool.tool, {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f}, color);
            if (selected) ImGui::GetWindowDrawList()->AddLine({lo.x + 1, lo.y + 4}, {lo.x + 1, hi.y - 4}, color, 2);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s (%s)", tool.name, ImGui::GetKeyName(tool.key));
            ImGui::PopID();
        }
        ImGui::Separator();
        auto& color = m_Canvas.Brush().color;
        if (ImGui::ColorButton("##Ink", ImVec4(color[0], color[1], color[2], color[3]),
            ImGuiColorEditFlags_AlphaPreviewHalf, {width, 30}))
            ImGui::OpenPopup("Foreground color");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Foreground color");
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
