#pragma once
#include "gui/ThemeTokens.h"
#include "gui/WorkspaceThemes.h"

namespace gui {

// Compatibility aliases for existing editor surfaces.
inline constexpr ImVec4 CanvasColor = theme::Editor::Canvas;
inline constexpr ImVec4 Gold = theme::Editor::Accent;
inline constexpr ImVec4 Muted = theme::Editor::TextMuted;

void ApplyGraphiteTheme(WorkspaceTheme theme = WorkspaceTheme::SilentOrbit);
inline const ImVec4& ActiveAccent() { return ImGui::GetStyleColorVec4(ImGuiCol_TabSelectedOverline); }
inline const ImVec4& ActiveMuted() { return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled); }
inline const ImVec4& CanvasSurround() { return ImGui::GetStyleColorVec4(ImGuiCol_DockingEmptyBg); }
void InitFonts(ImGuiIO& io);

} // namespace gui
