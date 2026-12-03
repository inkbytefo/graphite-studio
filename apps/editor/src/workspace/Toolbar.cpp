#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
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
    case Tool::Gradient: return Icon::Gradient;
    case Tool::Smudge: return Icon::Smudge;
    case Tool::BrushPath: return Icon::Pen;
    case Tool::Vector: return Icon::Pen;
    }
    return Icon::Brush;
}

void BrushPercent(const char* label, float& value, float min = 0.0f, float max = 100.0f) {
    float percent = value * 100.0f;
    if (ImGui::DragFloat(label, &percent, 1, min, max, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        value = percent / 100.0f;
}

float ButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label).x + 2.0f * ImGui::GetStyle().FramePadding.x;
}

}

void Workspace::RenderToolbar() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7, 8});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4, 2});
    const bool visible = ImGui::Begin("Tools", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
    if (visible) {
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = std::clamp((ImGui::GetContentRegionAvail().y - 117.0f) / float(IM_ARRAYSIZE(Tools)) - 2.0f, 25.0f, 35.0f);
        constexpr Tool order[]{Tool::Move, Tool::Marquee, Tool::Lasso, Tool::Brush, Tool::Eraser,
            Tool::Smudge, Tool::BrushPath, Tool::Gradient, Tool::Vector, Tool::Eyedropper, Tool::Hand, Tool::Zoom};
        for (const auto id : order) {
            const auto& tool = *std::find_if(std::begin(Tools), std::end(Tools), [id](const auto& info) { return info.tool == id; });
            if (id == Tool::Brush || id == Tool::Eyedropper || id == Tool::Hand) ImGui::Separator();
            ImGui::PushID(static_cast<int>(tool.tool));
            const bool selected = m_Canvas.ActiveTool() == tool.tool;
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive) : ImVec4{});
            const auto label = std::string(tool.name) + "###Tool";
            const bool activated = AccessibleIconButton(label.c_str(), {width, height});
            if (activated) m_Tool = tool.tool;
            ImGui::PopStyleColor();
            const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const auto color = ImGui::GetColorU32(selected ? ActiveAccent() : ImGui::GetStyleColorVec4(ImGuiCol_Text));
            m_Brand.DrawItemIcon(ToolIcon(tool.tool), std::min(height - 4.0f, 26.0f), color);
            if (selected) ImGui::GetWindowDrawList()->AddLine({lo.x + 1, lo.y + 4}, {lo.x + 1, hi.y - 4}, color, 2);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                const auto shortcut = ToolShortcutLabel(tool.name, tool.key);
                if (shortcut.empty()) ImGui::SetTooltip("%s", tool.name);
                else ImGui::SetTooltip("%s (%s)", tool.name, shortcut.c_str());
            }
            ImGui::PopID();
        }
        ImGui::Separator();
        auto& color = m_Canvas.Brush().color;
        if (ImGui::ColorButton("Foreground color##Ink", ImVec4(color[0], color[1], color[2], color[3]),
            ImGuiColorEditFlags_AlphaPreviewHalf, {width, 30}))
            ImGui::OpenPopup("Foreground color");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Foreground color");
        const float half = (width - ImGui::GetStyle().ItemSpacing.x) * .5f;
        if (AccessibleIconButton("Swap foreground and background colors###SwapColors", {half, 24})) std::swap(color, m_BackgroundInk);
        m_Brand.DrawItemIcon(Icon::SwapColor, 21, ImGui::GetColorU32(ActiveMuted()));
        ImGui::SetItemTooltip("Swap foreground and background colors");
        ImGui::SameLine();
        if (AccessibleIconButton("Reset foreground and background colors###ResetColors", {half, 24})) {
            color = core::BrushParams{}.color;
            m_BackgroundInk = {1, 1, 1, 1};
        }
        m_Brand.DrawItemIcon(Icon::ResetColor, 21, ImGui::GetColorU32(ActiveMuted()));
        ImGui::SetItemTooltip("Reset foreground and background colors");
        if (ImGui::BeginPopup("Foreground color")) {
            ImGui::ColorPicker4("##InkPicker", color.data(), ImGuiColorEditFlags_AlphaBar);
            ImGui::EndPopup();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void Workspace::RenderOptions() {
    const auto& style = ImGui::GetStyle();
    const float scale = ImGui::GetFontSize() / theme::Editor::BodyFontSize;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12 * scale, 5 * scale});
    const float height = ImGui::GetFrameHeight() + 10 * scale;
    ImGui::BeginChild("##ToolOptions", {0, height}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    const auto tool = m_Canvas.ActiveTool();
    for (const auto& info : Tools) {
        if (tool != info.tool) continue;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(info.name);
        break;
    }

    if (tool == Tool::Brush || tool == Tool::Eraser || tool == Tool::Smudge) {
        auto& brush = m_Canvas.Brush();
        const bool smudge = tool == Tool::Smudge;
        const auto* amount = smudge ? "Strength" : "Opacity";
        const auto* doc = Active();
        const bool mask = doc && doc->layers.EditingMask();
        const bool sampleFailed = smudge && m_Canvas.SmudgeCaptureFailed() && m_Canvas.SampleVisibleSmudge() && !mask;
        const auto moveToGroup = [&] { ImGui::SameLine(0, 17 * scale); };
        const float labels = ImGui::CalcTextSize("Size").x + ImGui::CalcTextSize("Hardness").x +
            ImGui::CalcTextSize(amount).x + 3 * style.ItemInnerSpacing.x;
        const float expanded = labels + (smudge ? 418.0f : 270.0f) * scale + ButtonWidth("Brush Studio…") +
            (sampleFailed ? ImGui::CalcTextSize("Sample unavailable").x + style.ItemSpacing.x : 0.0f);
        moveToGroup();
        const bool compact = ImGui::GetContentRegionAvail().x < expanded;
        const float valueWidth = std::clamp((ImGui::GetContentRegionAvail().x - labels -
            ButtonWidth("More…") - 3 * style.ItemSpacing.x) / 3.0f, 44.0f * scale, 87.0f * scale);
        ImGui::SetNextItemWidth(valueWidth);
        ImGui::DragFloat("Size", &brush.size, 1, 1, 500, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
        NativeAccessibleItem("Brush size", AccessibleRole::Slider);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(valueWidth);
        BrushPercent("Hardness", brush.hardness);
        NativeAccessibleItem("Brush hardness", AccessibleRole::Slider);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(valueWidth);
        BrushPercent(amount, smudge ? brush.smudgeStrength : brush.opacity);
        NativeAccessibleItem(amount, AccessibleRole::Slider);

        const auto brushExtras = [&](bool inlineRow) {
            if (smudge) {
                auto& visible = m_Canvas.SampleVisibleSmudge();
                int source = visible && !mask ? 1 : 0;
                ImGui::SetNextItemWidth(142 * scale);
                ImGui::BeginDisabled(mask);
                if (ImGui::Combo("##SmudgeSource", &source, "Active layer\0Visible layers\0")) visible = source != 0;
                ImGui::SetItemTooltip(mask ? "Mask editing samples its own grayscale values only."
                    : "Sample the chosen source; paint only on the selected layer.");
                ImGui::EndDisabled();
                if (sampleFailed) {
                    if (inlineRow) ImGui::SameLine();
                    ImGui::TextColored(theme::Editor::TextError, "Sample unavailable");
                }
                if (inlineRow) ImGui::SameLine();
            }
            if (AccessibleButton("Brush Studio…")) {
                m_ShowBrushStudio = true;
                m_FocusBrushStudio = true;
                if (!inlineRow) ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemTooltip("Manage and edit brushes");
        };

        ImGui::SameLine(0, 12 * scale);
        if (compact) {
            if (AccessibleButton("More…###BrushOptions")) ImGui::OpenPopup("##MoreBrushOptions");
            ImGui::SetItemTooltip("More brush options");
            if (ImGui::BeginPopup("##MoreBrushOptions")) {
                if (smudge) ImGui::TextDisabled("Sampling source");
                brushExtras(false);
                ImGui::EndPopup();
            }
        } else {
            brushExtras(true);
        }
    } else if (tool == Tool::Marquee || tool == Tool::Lasso) {
        ImGui::SameLine(0, 17 * scale);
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
        if (Enabled(Action::Deselect)) {
            ImGui::SameLine(0, 16 * scale);
            if (Enabled(Action::AddMask)) {
                if (AccessibleButton("Make mask")) Queue(Action::AddMask);
                ImGui::SameLine();
            }
            if (Enabled(Action::FillSelection)) {
                if (AccessibleButton("Fill selection")) Queue(Action::FillSelection);
                ImGui::SameLine();
            }
            if (AccessibleButton("Deselect")) Queue(Action::Deselect);
        }
    } else if (tool == Tool::Gradient || tool == Tool::BrushPath) {
        const bool gradient = tool == Tool::Gradient;
        m_Canvas.SetGradientEnd(m_BackgroundInk);
        ImGui::SameLine(0, 17 * scale);
        if (gradient) {
            int kind = static_cast<int>(m_Canvas.GradientMode());
            ImGui::SetNextItemWidth(100);
            if (ImGui::Combo("##GradientType", &kind, "Linear\0Radial\0"))
                m_Canvas.GradientMode() = static_cast<core::commands::GradientKind>(kind);
            ImGui::SetItemTooltip("Linear line or radial center and radius; uses foreground and background colors");
            ImGui::SameLine();
            const auto colorStop = [](const char* label, const char* popup, auto& color) {
                if (ImGui::ColorButton(label, {color[0], color[1], color[2], color[3]},
                    ImGuiColorEditFlags_AlphaPreviewHalf, {23, 24}))
                    ImGui::OpenPopup(popup);
                ImGui::SetItemTooltip("%s", popup);
                if (ImGui::BeginPopup(popup)) {
                    ImGui::ColorPicker4("##Stop", color.data(), ImGuiColorEditFlags_AlphaBar);
                    ImGui::EndPopup();
                }
            };
            colorStop("Gradient start", "Gradient start color", m_Canvas.Brush().color);
            ImGui::SameLine();
            colorStop("Gradient end", "Gradient end color", m_BackgroundInk);
        } else {
            ImGui::SetNextItemWidth(78);
            ImGui::DragFloat("Size", &m_Canvas.Brush().size, 1, 1, 500, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            if (AccessibleButton("Taper...")) ImGui::OpenPopup("Path taper");
            if (ImGui::BeginPopup("Path taper")) {
                auto& pressures = m_Canvas.PathPressures();
                BrushPercent("Start", pressures[0]);
                BrushPercent("End", pressures[1]);
                ImGui::TextDisabled("Brush pressure settings also apply.");
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (AccessibleButton("Studio...")) {
                m_ShowBrushStudio = true;
                m_FocusBrushStudio = true;
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!m_Canvas.HasPaintDraft());
        if (AccessibleButton("Apply")) m_Canvas.RequestPaintDraft();
        ImGui::SameLine();
        if (AccessibleButton("Cancel")) m_Canvas.CancelPaintDraft();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::GetContentRegionAvail().x > 160)
            ImGui::TextDisabled("%s", m_Canvas.HasPaintDraft() ? "Drag handles to adjust" : "Drag on the canvas");
    } else if (tool == Tool::Vector) {
        ImGui::SameLine(0, 17*scale);
        m_Canvas.RenderVectorControls();
    } else if (tool == Tool::Move) {
        if (const auto* doc = Active(); doc && doc->layers.Selected()) {
            const auto& props = doc->layers.Selected()->props;
            ImGui::SameLine(0, 17 * scale);
            ImGui::TextDisabled("X %d px     Y %d px", props.x, props.y);
        }
    } else if (tool == Tool::Zoom) {
        ImGui::SameLine(0, 17 * scale);
        ImGui::BeginDisabled(!Active());
        if (AccessibleButton("−")) Queue(Action::ZoomOut);
        ImGui::SameLine();
        if (AccessibleButton("+")) Queue(Action::ZoomIn);
        ImGui::EndDisabled();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

} // namespace gui
