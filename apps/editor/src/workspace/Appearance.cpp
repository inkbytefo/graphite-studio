#include "gui/Workspace.h"
#include "gui/Theme.h"
#include "gui/NativeAccessibility.h"
#include "core/Document.h"
#include "imgui_internal.h"
#include <utility>

namespace gui {

void Workspace::LoadThemes(const std::filesystem::path& configDirectory) {
    std::error_code error;
    if (!configDirectory.empty()) {
        std::filesystem::create_directories(configDirectory, error);
        if (!error) m_ThemeDirectory = configDirectory;
    }
    ActivateTheme(m_ThemeDirectory.empty() ? WorkspaceTheme::SilentOrbit :
        ReadWorkspaceTheme(m_ThemeDirectory / "theme-v1.txt"));
}

Workspace::Docks Workspace::DefaultDocks(WorkspaceTheme theme) const {
    Docks docks;
    if (theme == WorkspaceTheme::Atelier) docks.reference = true;
    return docks;
}

void Workspace::SaveThemeLayout() {
    if (!ImGui::GetCurrentContext()) return;
    size_t size = 0;
    const auto* ini = ImGui::SaveIniSettingsToMemory(&size);
    m_ThemeLayouts[ThemeIndex(m_Theme)].assign(ini, size);
    if (!m_ThemeLayoutPath.empty()) ImGui::SaveIniSettingsToDisk(m_ThemeLayoutPath.c_str());
}

void Workspace::LoadThemeLayout() {
    ImGui::ClearIniSettings();
    const auto& local = m_ThemeLayouts[ThemeIndex(m_Theme)];
    const auto file = ThemeLayoutFile(m_ThemeDirectory, m_Theme);
    m_ThemeLayoutPath = file.empty() ? std::string{} : core::PathText(file);
    ImGui::GetIO().IniFilename = m_ThemeLayoutPath.empty() ? nullptr : m_ThemeLayoutPath.c_str();
    if (!local.empty()) ImGui::LoadIniSettingsFromMemory(local.data(), local.size());
    else if (!m_ThemeLayoutPath.empty()) ImGui::LoadIniSettingsFromDisk(m_ThemeLayoutPath.c_str());
    ImGui::GetCurrentContext()->SettingsDirtyTimer = 0;
}

void Workspace::ActivateTheme(WorkspaceTheme theme) {
    m_Theme = theme;
    m_Docks = m_ThemeDocks[ThemeIndex(theme)].value_or(DefaultDocks(theme));
    ApplyGraphiteTheme(theme);
    m_UnscaledStyle.reset();
    m_AppliedAccessibilityScale = 0;
    m_Reset = false;
    m_SelectAtelierLayers = false;
    LoadThemeLayout();
}

void Workspace::PrepareThemeFrame() {
    if (!m_RequestedTheme || m_Canvas.Busy() || m_Canvas.Transforming() || m_Transfer || m_Property.layer)
        return;
    const auto requested = *std::exchange(m_RequestedTheme, std::nullopt);
    if (requested == m_Theme) return;
    m_ThemeDocks[ThemeIndex(m_Theme)] = m_Docks;
    SaveThemeLayout();
    ActivateTheme(requested);
    std::string error;
    if (!m_ThemeDirectory.empty() && !StoreWorkspaceTheme(m_ThemeDirectory / "theme-v1.txt", requested, error))
        Report(error, true);
    else
        Report(std::string("Workspace: ") + WorkspaceThemes[ThemeIndex(requested)].name);
}

void Workspace::RenderAppearanceMenu() {
    if (!ImGui::BeginMenu("Appearance")) return;
    for (const auto& theme : WorkspaceThemes) {
        if (AccessibleMenuItem(theme.name, nullptr, theme.id == m_Theme))
            m_RequestedTheme = theme.id;
        ImGui::SetItemTooltip("%s", theme.purpose);
    }
    ImGui::EndMenu();
}

} // namespace gui
