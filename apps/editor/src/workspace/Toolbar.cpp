#include "gui/Workspace.h"
#include "core/BrushTipTexture.h"
#include "platform/FileDialogs.h"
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
    case Tool::Smudge: return Icon::HealingBrush;
    case Tool::BrushPath: return Icon::Pen;
    }
    return Icon::Brush;
}

void BrushPercent(const char* label, float& value, float min = 0.0f, float max = 100.0f) {
    float percent = value * 100.0f;
    if (ImGui::DragFloat(label, &percent, 1, min, max, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        value = percent / 100.0f;
}

void BrushSettings(core::BrushParams& brush, const char* tabletStatus, bool textures,
                   std::array<char, 4096>& tipPath, std::string& tipName, std::string& tipError, bool& showTipPath) {
    if (AccessibleButton("Brush...")) ImGui::OpenPopup("Brush settings");
    ImGui::SetItemTooltip("Presets, tip, flow, spacing, smoothing and pen pressure");
    if (!ImGui::BeginPopup("Brush settings")) return;
    ImGui::TextUnformatted("Brush settings");
    ImGui::Separator();
    ImGui::PushItemWidth(144);
    if (ImGui::BeginCombo("Preset", "Choose a preset")) {
        for (int i = 0; i < static_cast<int>(core::BrushPreset::Count); ++i) {
            if (ImGui::Selectable(core::BrushPresetNames[i]))
                brush = ApplyBrushPreset(brush, static_cast<core::BrushPreset>(i));
        }
        ImGui::EndCombo();
    }
    int tip = static_cast<int>(brush.tip);
    if (ImGui::Combo("Tip", &tip, core::BrushTipNames, IM_ARRAYSIZE(core::BrushTipNames)))
        brush.tip = static_cast<core::BrushTip>(tip);
    if (textures) {
        const auto grain = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Grain);
        const auto dry = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Dry);
        const char* name = !brush.tipTexture ? "Solid" : brush.tipTexture == grain ? "Grain"
            : brush.tipTexture == dry ? "Dry brush" : tipName.c_str();
        if (ImGui::BeginCombo("Tip texture", name)) {
            if (ImGui::Selectable("Solid", !brush.tipTexture)) brush.tipTexture.reset();
            if (ImGui::Selectable("Grain", brush.tipTexture == grain)) brush.tipTexture = grain;
            if (ImGui::Selectable("Dry brush", brush.tipTexture == dry)) brush.tipTexture = dry;
            ImGui::EndCombo();
        }
        const auto load = [&](std::string_view path) {
            try {
                const auto file = core::PathFromText(path);
                const auto loaded = core::LoadBrushTipTexture(file, tipError);
                if (!loaded) return;
                tipName = core::PathText(file.filename());
                brush.tipTexture = loaded;
                tipError.clear();
                showTipPath = false;
            } catch (const std::exception&) { tipError = "Could not load that brush image."; }
        };
        if (AccessibleButton("Load tip image...")) {
#ifdef _WIN32
            const auto path = platform::ChooseFile(platform::DialogMode::Open);
            if (!path.empty()) load(path);
            else showTipPath = true;
#else
            showTipPath = !showTipPath;
#endif
        }
        ImGui::SetItemTooltip("Black deposits paint; white and transparent areas leave gaps.");
        if (showTipPath) {
            ImGui::SetNextItemWidth(255);
            const bool enter = ImGui::InputTextWithHint("##BrushTipPath", "Local image path",
                tipPath.data(), tipPath.size(), ImGuiInputTextFlags_EnterReturnsTrue);
            NativeAccessibleItem("Local brush tip image path", AccessibleRole::Entry);
            if ((AccessibleButton("Load tip") || enter) && tipPath[0]) load(tipPath.data());
        }
        if (!tipError.empty()) ImGui::TextWrapped("%s", tipError.c_str());
    }
    BrushPercent("Flow", brush.flow);
    ImGui::SetItemTooltip("Reduces paint per dab. Overlapping dabs build up.");
    BrushPercent("Spacing", brush.spacing, core::BrushMinSpacing * 100.0f, core::BrushMaxSpacing * 100.0f);
    ImGui::SetItemTooltip("Distance between dabs as a fraction of the brush diameter.");
    BrushPercent("Smoothing", brush.smoothing);
    ImGui::SetItemTooltip("Smooths motion while drawing and closes the remaining distance on release.");
    ImGui::PopItemWidth();
    ImGui::Separator();
    ImGui::Checkbox("Pressure controls size", &brush.pressureSize);
    ImGui::Checkbox("Pressure controls opacity", &brush.pressureOpacity);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 260);
    ImGui::TextDisabled("%s", tabletStatus);
    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
}
}

void Workspace::RenderToolbar() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7, 10});
    const bool visible = ImGui::Begin("Tools", nullptr, ImGuiWindowFlags_NoCollapse);
    if (visible) {
        const float width = ImGui::GetContentRegionAvail().x;
        for (const auto& tool : Tools) {
            ImGui::PushID(static_cast<int>(tool.tool));
            const bool selected = m_Canvas.ActiveTool() == tool.tool;
            if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
            const auto label = std::string(tool.name) + "###Tool";
            const bool activated = AccessibleIconButton(label.c_str(), {width, 34});
            if (activated) m_Tool = tool.tool;
            if (selected) ImGui::PopStyleColor();
            const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const auto color = ImGui::GetColorU32(selected ? Gold : ImGui::GetStyleColorVec4(ImGuiCol_Text));
            m_Brand.DrawItemIcon(ToolIcon(tool.tool), 27, color);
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
        m_Brand.DrawItemIcon(Icon::SwapColor, 21, ImGui::GetColorU32(Muted));
        ImGui::SetItemTooltip("Swap foreground and background colors");
        ImGui::SameLine();
        if (AccessibleIconButton("Reset foreground and background colors###ResetColors", {half, 24})) {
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

    if (tool == Tool::Brush || tool == Tool::Eraser || tool == Tool::Smudge) {
        auto& brush = m_Canvas.Brush();
        ImGui::SameLine(112);
        ImGui::SetNextItemWidth(105);
        ImGui::DragFloat("Size", &brush.size, 1, 1, 500, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85);
        BrushPercent("Hardness", brush.hardness);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85);
        if (tool == Tool::Smudge) {
            BrushPercent("Strength", brush.smudgeStrength);
            ImGui::SetItemTooltip("Drag existing paint; does not use the foreground color");
        } else {
            BrushPercent("Opacity", brush.opacity);
        }
        ImGui::SameLine();
        BrushSettings(brush, m_Tablet.Description(), tool != Tool::Smudge,
            m_BrushTipPath, m_BrushTipName, m_BrushTipError, m_ShowBrushTipPath);
        if (tool == Tool::Smudge) {
            ImGui::SameLine();
            auto& visible = m_Canvas.SampleVisibleSmudge();
            const auto* doc = Active();
            const bool mask = doc && doc->layers.EditingMask();
            int source = visible && !mask ? 1 : 0;
            ImGui::SetNextItemWidth(145);
            ImGui::BeginDisabled(mask);
            if (ImGui::Combo("##SmudgeSource", &source, "Active layer\0Visible layers\0")) visible = source != 0;
            ImGui::EndDisabled();
            ImGui::SetItemTooltip(mask ? "Mask editing samples its own grayscale values only."
                : "Pick up what is visible, but write only to the selected layer.");
            if (m_Canvas.SmudgeCaptureFailed() && visible && !mask) {
                ImGui::SameLine();
                ImGui::TextDisabled("Could not sample visible layers");
            }
        }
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
        if (AccessibleButton("Deselect")) Queue(Action::Deselect);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!Enabled(Action::AddMask) || !Enabled(Action::Deselect));
        if (AccessibleButton("Make mask")) Queue(Action::AddMask);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!Enabled(Action::FillSelection));
        if (AccessibleButton("Fill selection")) Queue(Action::FillSelection);
        ImGui::SetItemTooltip("Fill the selection with the foreground color");
        ImGui::EndDisabled();
    } else if (tool == Tool::Gradient || tool == Tool::BrushPath) {
        const bool gradient = tool == Tool::Gradient;
        m_Canvas.SetGradientEnd(m_BackgroundInk);
        ImGui::SameLine(112);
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
            BrushSettings(m_Canvas.Brush(), m_Tablet.Description(), true,
                m_BrushTipPath, m_BrushTipName, m_BrushTipError, m_ShowBrushTipPath);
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
    } else if (tool == Tool::Move) {
        if (const auto* doc = Active(); doc && doc->layers.Selected()) {
            const auto& props = doc->layers.Selected()->props;
            ImGui::SameLine(112);
            ImGui::TextDisabled("X %d px     Y %d px", props.x, props.y);
        }
    } else if (tool == Tool::Zoom) {
        ImGui::SameLine(112);
        ImGui::BeginDisabled(!Active());
        if (AccessibleButton("−")) Queue(Action::ZoomOut);
        ImGui::SameLine();
        if (AccessibleButton("+")) Queue(Action::ZoomIn);
        ImGui::EndDisabled();
    }

    const auto& style = ImGui::GetStyle();
    const auto buttonWidth = [&](const char* label, float minimum) {
        return std::max(minimum, ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x);
    };
    const auto* focusLabel = m_Focus ? "Docks" : "Focus";
    const float fitWidth = buttonWidth("Fit", 50);
    const float actualWidth = buttonWidth("100%", 52);
    const float focusWidth = buttonWidth(focusLabel, 55);
    const float controlsWidth = fitWidth + actualWidth + focusWidth + 2 * style.ItemSpacing.x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - controlsWidth - style.WindowPadding.x));
    ImGui::BeginDisabled(!Active());
    if (AccessibleButton("Fit", {fitWidth, 0})) Queue(Action::Fit);
    ImGui::SameLine();
    if (AccessibleButton("100%", {actualWidth, 0})) Queue(Action::Actual);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (AccessibleButton(focusLabel, {focusWidth, 0})) Queue(Action::Focus);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace gui
