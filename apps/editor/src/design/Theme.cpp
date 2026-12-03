#include "gui/Theme.h"
#include <filesystem>

namespace gui {
namespace tokens = theme::Editor;
void ApplyGraphiteTheme() {
    auto& style = ImGui::GetStyle();
    const auto dpi = style.FontScaleDpi;
    style = ImGuiStyle{};
    style.FontScaleDpi = dpi;
    ImGui::StyleColorsDark();
    style.WindowPadding = tokens::WindowPadding;
    style.FramePadding = tokens::FramePadding;
    style.ItemSpacing = tokens::ItemSpacing;
    style.ItemInnerSpacing = tokens::ItemInnerSpacing;
    style.WindowRounding = tokens::WindowRounding;
    style.FrameRounding = tokens::FrameRounding;
    style.PopupRounding = tokens::PopupRounding;
    style.TabRounding = tokens::TabRounding;
    style.ScrollbarRounding = tokens::ScrollbarRounding;
    style.GrabRounding = tokens::GrabRounding;
    style.WindowBorderSize = tokens::WindowBorderSize;
    style.WindowMinSize = tokens::WindowMinSize;
    style.DockingSeparatorSize = tokens::DockingSeparatorSize;
    style.ScrollbarSize = tokens::ScrollbarSize;

    auto* c = style.Colors;
    c[ImGuiCol_Text] = tokens::Text;
    c[ImGuiCol_TextDisabled] = tokens::TextMuted;
    c[ImGuiCol_WindowBg] = tokens::Panel;
    c[ImGuiCol_ChildBg] = tokens::Panel;
    c[ImGuiCol_PopupBg] = tokens::Popup;
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = tokens::Border;
    c[ImGuiCol_FrameBg] = tokens::Input;
    c[ImGuiCol_FrameBgHovered] = tokens::Hover;
    c[ImGuiCol_FrameBgActive] = tokens::Selected;
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = tokens::Panel;
    c[ImGuiCol_MenuBarBg] = tokens::MenuBar;
    c[ImGuiCol_Button] = tokens::Button;
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_HeaderHovered] = tokens::Hover;
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] = tokens::Selected;
    c[ImGuiCol_Header] = tokens::Button;
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = tokens::MenuBar;
    c[ImGuiCol_TabHovered] = tokens::Hover;
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = tokens::Input;
    c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_TabDimmedSelectedOverline] = tokens::Accent;
    c[ImGuiCol_DockingEmptyBg] = tokens::Canvas;
    c[ImGuiCol_DockingPreview] = tokens::DockPreview;
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = tokens::Accent;
    c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = tokens::Selected;
    c[ImGuiCol_ResizeGrip] = tokens::Border;
    c[ImGuiCol_DragDropTarget] = c[ImGuiCol_NavCursor] = tokens::Accent;
    c[ImGuiCol_TextSelectedBg] = tokens::TextSelection;
    c[ImGuiCol_ScrollbarGrab] = tokens::Border;
    c[ImGuiCol_ScrollbarGrabHovered] = tokens::Hover;
    c[ImGuiCol_ScrollbarGrabActive] = tokens::Selected;
    c[ImGuiCol_ModalWindowDimBg] = tokens::ModalDim;
}

void InitFonts(ImGuiIO& io) {
#ifdef _WIN32
    constexpr auto font = "C:/Windows/Fonts/segoeui.ttf";
#else
    constexpr auto font = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
    std::error_code error;
    if (std::filesystem::is_regular_file(font, error) && io.Fonts->AddFontFromFileTTF(font, tokens::BodyFontSize)) return;
    ImFontConfig config;
    config.SizePixels = tokens::BodyFontSize;
    io.Fonts->AddFontDefault(&config);
}

} // namespace gui
