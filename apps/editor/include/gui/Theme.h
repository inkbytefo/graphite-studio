#pragma once
#include "gui/ThemeTokens.h"

namespace gui {

// Compatibility aliases for existing editor surfaces.
inline constexpr ImVec4 CanvasColor = theme::Editor::Canvas;
inline constexpr ImVec4 Gold = theme::Editor::Accent;
inline constexpr ImVec4 Muted = theme::Editor::TextMuted;

void ApplyGraphiteTheme();
void InitFonts(ImGuiIO& io);

} // namespace gui
