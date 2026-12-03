#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <cstdio>
#include <fstream>

namespace gui {
namespace {

constexpr ImGuiKeyChord Ctrl = ImGuiMod_Ctrl;
constexpr ImGuiKeyChord Alt = ImGuiMod_Alt;
constexpr std::array PanelNames{"Canvas", "Tools", "Layers", "Properties", "Color", "History", ReferencePanel::WindowTitle, NavigatorPanel::WindowTitle,
    BrushStudioPanel::ShelfWindowTitle, PrintroomProof::WindowTitle};
std::string CommandId(const char* name) { return "command:" + std::string(name); }
std::string ToolId(std::string_view name) { return "tool:" + std::string(name); }

} // namespace

std::vector<AccessibilityBinding> Workspace::AccessibilityBindings() const {
    std::vector<AccessibilityBinding> result;
    for (const auto& command : CommandList())
        if (command.chord) result.push_back({CommandId(command.text), command.text, command.chord});
    for (const auto& tool : Tools)
        result.push_back({ToolId(tool.name), std::string(tool.name) + " tool", tool.key});
    result.push_back({"system.accessibility", "Open accessibility", Ctrl | ImGuiMod_Shift | ImGuiKey_F6, false});
    result.push_back({"system.panel", "Focus next workspace panel", Ctrl | ImGuiKey_F6, false});
    result.push_back({"system.redo", "Alternate redo", Ctrl | ImGuiKey_Y, false});
    result.push_back({"system.zoom-in", "Alternate zoom in", Ctrl | ImGuiKey_KeypadAdd, false});
    result.push_back({"system.zoom-out", "Alternate zoom out", Ctrl | ImGuiKey_KeypadSubtract, false});
    result.push_back({"system.previous-layer", "Previous layer", Alt | ImGuiKey_LeftBracket, false});
    result.push_back({"system.next-layer", "Next layer", Alt | ImGuiKey_RightBracket, false});
    return result;
}

ImGuiKeyChord Workspace::EffectiveChord(const Command& command) const {
    return command.chord ? m_Accessibility.Binding(CommandId(command.text), command.chord) : 0;
}

std::string Workspace::ShortcutLabel(const Command& command) const {
    if (!command.chord && command.shortcut) return command.shortcut;
    const auto chord = EffectiveChord(command);
    if (!chord) return {};
    if (chord == command.chord && command.shortcut) return command.shortcut;
    return ShortcutText(chord);
}

std::string Workspace::ActionShortcutLabel(Action action) const {
    for (const auto& command : CommandList())
        if (command.action == action) return ShortcutLabel(command);
    return {};
}

ImGuiKeyChord Workspace::EffectiveToolChord(std::string_view name, ImGuiKeyChord fallback) const {
    return m_Accessibility.Binding(ToolId(name), fallback);
}

std::string Workspace::ToolShortcutLabel(std::string_view name, ImGuiKeyChord fallback) const {
    const auto chord = EffectiveToolChord(name, fallback);
    return chord ? ShortcutText(chord) : std::string{};
}

void Workspace::LoadAccessibility(std::filesystem::path file) {
    m_AccessibilityFile = std::move(file);
    std::error_code error;
    if (!std::filesystem::exists(m_AccessibilityFile, error) || error) return;
    if (std::filesystem::file_size(m_AccessibilityFile, error) > 32768 || error) {
        Report("Accessibility preferences could not be read. Defaults were used.", true);
        return;
    }
    std::ifstream input(m_AccessibilityFile);
    if (!m_Accessibility.Read(input, AccessibilityBindings()))
        Report("Accessibility preferences could not be read. Defaults were used.", true);
}

bool Workspace::SaveAccessibility(const AccessibilitySettings& settings) {
    if (m_AccessibilityFile.empty()) {
        Report("Accessibility preferences apply to this session only.", true);
        return true;
    }
    try {
        core::StagedFile staging(m_AccessibilityFile);
        std::ofstream output(staging.Temporary());
        output.exceptions(std::ios::badbit | std::ios::failbit);
        settings.Write(output);
        output.close();
        staging.Publish(true);
        return true;
    } catch (const std::exception&) {
        m_AccessibilityError = "Could not save accessibility preferences.";
        return false;
    }
}

void Workspace::ApplyAccessibility() {
    auto& io = ImGui::GetIO();
    io.ConfigNavCursorVisibleAlways = m_Accessibility.alwaysShowFocus;
    if (const auto index = std::exchange(m_PendingPanelFocus, {}); index && Active() && !m_Focus) {
        ImGui::SetWindowFocus(PanelNames[*index]);
        ImGui::SetNavCursorVisible(true);
    }
    auto& style = ImGui::GetStyle();
    if (!m_UnscaledStyle) m_UnscaledStyle = style;
    if (m_AppliedAccessibilityScale == m_Accessibility.scalePercent) return;
    const auto dpi = style.FontScaleDpi;
    style = *m_UnscaledStyle;
    const auto scale = m_Accessibility.scalePercent / 100.0f;
    if (scale != 1.0f) style.ScaleAllSizes(scale);
    style.FontScaleMain *= scale;
    style.FontScaleDpi = dpi;
    m_AppliedAccessibilityScale = m_Accessibility.scalePercent;
}

void Workspace::CyclePanelFocus() {
    if (!Active() || m_Focus) return;
    const std::array enabled{true, true, m_Docks.layers, m_Docks.properties, m_Docks.color, m_Docks.history, m_Docks.reference, m_Docks.navigator,
        m_ShowBrushShelf, m_ShowProof};
    for (std::size_t i = 0; i < PanelNames.size(); ++i) {
        m_PanelFocusIndex = (m_PanelFocusIndex + 1) % PanelNames.size();
        if (!enabled[m_PanelFocusIndex]) continue;
        ImGui::SetWindowFocus(PanelNames[m_PanelFocusIndex]);
        ImGui::SetNavCursorVisible(true);
        return;
    }
}

void Workspace::RenderPanelFocusMenu() {
    if (!ImGui::BeginMenu("Focus panel", Active() && !m_Focus)) return;
    const std::array enabled{true, true, m_Docks.layers, m_Docks.properties, m_Docks.color, m_Docks.history, m_Docks.reference, m_Docks.navigator,
        m_ShowBrushShelf, m_ShowProof};
    for (std::size_t i = 0; i < PanelNames.size(); ++i) {
        if (!ImGui::MenuItem(PanelNames[i], nullptr, false, enabled[i])) continue;
        m_PanelFocusIndex = i;
        // Focus after the menu closes, otherwise restoring menu focus can win.
        m_PendingPanelFocus = i;
    }
    ImGui::EndMenu();
}

void Workspace::RenderAccessibility() {
    if (std::exchange(m_ShowAccessibility, false)) {
        m_AccessibilityDraft = m_Accessibility;
        m_AccessibilitySelected.clear();
        m_AccessibilityError.clear();
        m_AccessibilityChordText.fill(0);
        ImGui::OpenPopup("Accessibility preferences");
    }
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    const float availableWidth = std::max(1.f, viewport->WorkSize.x - 32.f);
    const float availableHeight = std::max(1.f, viewport->WorkSize.y - 32.f);
    const float width = std::min(availableWidth, 585.f * m_Accessibility.scalePercent / 100.f);
    ImGui::SetNextWindowSize({width, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints({std::min(280.f, availableWidth), 0}, {availableWidth, availableHeight});
    if (!ImGui::BeginPopupModal("Accessibility preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const auto definitions = AccessibilityBindings();
    auto& draft = m_AccessibilityDraft;
    auto selected = std::ranges::find_if(definitions, [&](const auto& d) { return d.id == m_AccessibilitySelected; });
    const auto loadChord = [&](const AccessibilityBinding& d) {
        const auto text = ShortcutText(draft.Binding(d));
        std::snprintf(m_AccessibilityChordText.data(), m_AccessibilityChordText.size(), "%s", text.c_str());
    };

    ImGui::TextWrapped("Navigate with Tab and arrow keys. Use Ctrl+F6 to focus the next editor panel.");
    ImGui::SetNextItemWidth(175);
    ImGui::SliderInt("Interface scale", &draft.scalePercent, AccessibilitySettings::MinScale,
        AccessibilitySettings::MaxScale, "%d%%");
    NativeAccessibleItem("Interface scale", AccessibleRole::Slider);
    AccessibleCheckbox("Always show keyboard focus", &draft.alwaysShowFocus);
    ImGui::Separator();
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x -
        ImGui::CalcTextSize("Command or tool").x - ImGui::GetStyle().ItemInnerSpacing.x));
    const bool commandCombo = ImGui::BeginCombo("Command or tool",
        selected == definitions.end() ? "Choose a shortcut" : selected->label.c_str());
    if (!commandCombo) NativeAccessibleItem("Command or tool", AccessibleRole::ComboBox);
    if (commandCombo) {
        for (auto it = definitions.begin(); it != definitions.end(); ++it) {
            if (!it->customizable || !ImGui::Selectable(it->label.c_str(), selected == it)) continue;
            selected = it;
            m_AccessibilitySelected = it->id;
            loadChord(*it);
            m_AccessibilityError.clear();
        }
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(selected == definitions.end());
    ImGui::SetNextItemWidth(185);
    if (ImGui::InputText("Shortcut", m_AccessibilityChordText.data(), m_AccessibilityChordText.size()))
        m_AccessibilityError.clear();
    NativeAccessibleItem("Shortcut", AccessibleRole::Entry);
    if (AccessibleButton("Set shortcut") && selected != definitions.end()) {
        const auto chord = ParseShortcut(m_AccessibilityChordText.data());
        if (!chord) m_AccessibilityError = "Enter a key such as Ctrl+Shift+J or None.";
        else if (!draft.SetBinding(selected->id, *chord, definitions))
            m_AccessibilityError = "That shortcut is reserved or already in use.";
        else {
            m_AccessibilityError.clear();
            loadChord(*selected);
        }
    }
    ImGui::SameLine();
    if (AccessibleButton("Reset shortcut") && selected != definitions.end()) {
        if (!draft.SetBinding(selected->id, selected->defaultChord, definitions))
            m_AccessibilityError = "The default shortcut is currently assigned to another command.";
        else {
            m_AccessibilityError.clear();
            loadChord(*selected);
        }
    }
    ImGui::EndDisabled();
    if (AccessibleButton("Reset all shortcuts")) {
        draft.ResetBindings();
        m_AccessibilityError.clear();
        if (selected != definitions.end()) loadChord(*selected);
    }
    ImGui::TextWrapped("Use a letter, number, function key or punctuation. Enter None to disable a shortcut. Navigation and system shortcuts stay reserved.");
    if (!m_AccessibilityError.empty()) ImGui::TextWrapped("%s", m_AccessibilityError.c_str());
    ImGui::Separator();
    if (AccessibleButton("Save preferences") && SaveAccessibility(draft)) {
        m_Accessibility = draft;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace gui
