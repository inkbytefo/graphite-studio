#pragma once

#include "imgui.h"

namespace gui::theme {

// Editor colors are functional roles, not sampled artwork colors.
namespace Editor {
inline constexpr ImVec4 Canvas{0.075f, 0.075f, 0.080f, 1.0f};
inline constexpr ImVec4 Accent{0.62f, 0.78f, 0.98f, 1.0f};
inline constexpr ImVec4 Text{0.93f, 0.93f, 0.94f, 1.0f};
inline constexpr ImVec4 TextMuted{0.75f, 0.75f, 0.77f, 1.0f};
inline constexpr ImVec4 TextError{1.0f, 0.66f, 0.57f, 1.0f};
inline constexpr ImVec4 Panel{0.133f, 0.133f, 0.141f, 1.0f};
inline constexpr ImVec4 Input{0.183f, 0.183f, 0.193f, 1.0f};
inline constexpr ImVec4 Border{0.247f, 0.247f, 0.263f, 1.0f};
inline constexpr ImVec4 Hover{0.218f, 0.218f, 0.231f, 1.0f};
inline constexpr ImVec4 Selected{0.205f, 0.263f, 0.335f, 1.0f};
inline constexpr ImVec4 Button{0.169f, 0.169f, 0.181f, 1.0f};
inline constexpr ImVec4 Popup{0.177f, 0.177f, 0.189f, 1.0f};
inline constexpr ImVec4 MenuBar{0.112f, 0.112f, 0.119f, 1.0f};
inline constexpr ImVec4 DockPreview{Accent.x, Accent.y, Accent.z, 0.38f};
inline constexpr ImVec4 TextSelection{Accent.x, Accent.y, Accent.z, 0.29f};
inline constexpr ImVec4 ModalDim{0.02f, 0.02f, 0.02f, 0.70f};
inline constexpr ImVec4 PreviewModalDim{0, 0, 0, 0};
inline constexpr float PreviewModalWidth = 343.0f;
inline constexpr float PreviewModalSideMargin = 16.0f;
inline constexpr float PreviewModalTop = 96.0f;
inline constexpr float PreviewModalCompactTop = 32.0f;
inline constexpr float PreviewModalCompactHeight = 620.0f;

inline constexpr ImVec2 WindowPadding{12, 11};
inline constexpr ImVec2 FramePadding{9, 6};
inline constexpr ImVec2 ItemSpacing{8, 7};
inline constexpr ImVec2 ItemInnerSpacing{6, 4};
inline constexpr ImVec2 WindowMinSize{46, 48};
inline constexpr float WindowRounding = 8;
inline constexpr float FrameRounding = 5;
inline constexpr float PopupRounding = 9;
inline constexpr float TabRounding = 5;
inline constexpr float ScrollbarRounding = 3;
inline constexpr float GrabRounding = 2;
inline constexpr float WindowBorderSize = 1;
inline constexpr float DockingSeparatorSize = 2;
inline constexpr float ScrollbarSize = 10;
inline constexpr float BodyFontSize = 15.0f;
}

// The welcome UI uses the same roles; gallery artwork retains its original colors.
namespace Welcome {
inline constexpr ImU32 ImageMatte = IM_COL32(27, 27, 29, 255);
inline constexpr ImU32 TitleText = IM_COL32(237, 237, 240, 255);
inline constexpr ImU32 SecondaryText = IM_COL32(191, 191, 196, 255);
inline constexpr ImU32 Divider = IM_COL32(63, 63, 67, 255);
inline constexpr ImU32 CardCaption = IM_COL32(36, 36, 39, 255);
inline constexpr ImU32 PrimaryShortcut = IM_COL32(33, 45, 65, 255);
inline constexpr ImVec4 Primary = Editor::Accent;
inline constexpr ImVec4 PrimaryHover{.72f, .84f, .99f, 1};
inline constexpr ImVec4 PrimaryPressed{.55f, .71f, .92f, 1};
inline constexpr ImVec4 PrimaryText{.08f, .09f, .11f, 1};

inline constexpr float MaxWidth = 1180.0f;
inline constexpr float HorizontalMargin = 48.0f;
inline constexpr float RailFraction = .24f;
inline constexpr float RailMinWidth = 210.0f;
inline constexpr float RailMaxWidth = 285.0f;
inline constexpr float NarrowWidth = 900.0f;
inline constexpr float NarrowGap = 26.0f;
inline constexpr float WideGap = 54.0f;
inline constexpr float CompactHeight = 640.0f;
inline constexpr float CompactTop = 25.0f;
inline constexpr float GalleryMinHeight = 268.0f;
inline constexpr float GalleryMaxHeight = 434.0f;
inline constexpr float ArtworkCompactHeight = 93.0f;
inline constexpr float ArtworkHeight = 142.0f;
inline constexpr float GalleryHeadingSize = 36.0f;
inline constexpr float RailHeadingSize = 23.0f;
inline constexpr float EmptyHeadingSize = 20.0f;
inline constexpr float GalleryHeadingInset = 64.0f;
inline constexpr float ActionHeight = 42.0f;
inline constexpr float PresetHeight = 36.0f;
inline constexpr float CardRadius = 4.0f;
}

// The brief splash is a paper-and-copper composition, not an editor palette.
namespace Splash {
inline constexpr ImU32 Paper = IM_COL32(231, 215, 184, 255);
inline constexpr ImU32 Ink = IM_COL32(33, 29, 24, 255);
inline constexpr ImU32 Secondary = IM_COL32(95, 74, 54, 255);
inline constexpr ImU32 Copper = IM_COL32(155, 78, 41, 255);
inline constexpr ImU32 Rule = IM_COL32(169, 147, 114, 255);
inline constexpr ImU32 Shadow = IM_COL32(11, 10, 9, 255);
inline constexpr ImU32 Border = IM_COL32(109, 79, 50, 255);
inline constexpr float Height = 480.0f;
inline constexpr float PanelWidth = 344.0f;
inline constexpr float StudyAspect = 1.5f;
inline constexpr float MaxViewportWidth = .94f;
inline constexpr float MaxViewportHeight = .9f;
inline constexpr float TitleSize = 51.0f;
}

} // namespace gui::theme
