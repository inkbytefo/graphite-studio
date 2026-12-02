#pragma once
#include "imgui.h"

namespace gui {

inline constexpr ImVec4 CanvasColor{0.103f, 0.100f, 0.091f, 1.0f};
inline constexpr ImVec4 Gold{0.82f, 0.71f, 0.53f, 1.0f};
inline constexpr ImVec4 Muted{0.62f, 0.60f, 0.55f, 1.0f};

void ApplyGraphiteTheme();
void InitFonts(ImGuiIO& io);

} // namespace gui
