#include "gui/Theme.h"
#include <filesystem>

namespace gui {

void ApplyGraphiteTheme() {
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {12, 11};
    style.FramePadding = {9, 6};
    style.ItemSpacing = {8, 7};
    style.ItemInnerSpacing = {6, 4};
    style.WindowRounding = 0;
    style.FrameRounding = 3;
    style.PopupRounding = 5;
    style.TabRounding = 3;
    style.ScrollbarRounding = 3;
    style.GrabRounding = 2;
    style.WindowBorderSize = 1;
    style.WindowMinSize = {46, 48};
    style.DockingSeparatorSize = 2;
    style.ScrollbarSize = 10;

    const ImVec4 panel{0.147f, 0.143f, 0.130f, 1.0f};
    const ImVec4 input{0.101f, 0.098f, 0.090f, 1.0f};
    const ImVec4 border{0.229f, 0.220f, 0.197f, 1.0f};
    const ImVec4 hover{0.253f, 0.236f, 0.195f, 1.0f};
    const ImVec4 selected{0.315f, 0.269f, 0.201f, 1.0f};
    const ImVec4 tab{0.177f, 0.169f, 0.149f, 1.0f};
    auto* c = style.Colors;
    c[ImGuiCol_Text] = {0.91f, 0.89f, 0.84f, 1.0f};
    c[ImGuiCol_TextDisabled] = Muted;
    c[ImGuiCol_WindowBg] = panel;
    c[ImGuiCol_PopupBg] = {0.170f, 0.163f, 0.147f, 1.0f};
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = border;
    c[ImGuiCol_FrameBg] = input;
    c[ImGuiCol_FrameBgHovered] = hover;
    c[ImGuiCol_FrameBgActive] = selected;
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = panel;
    c[ImGuiCol_MenuBarBg] = {0.119f, 0.113f, 0.099f, 1.0f};
    c[ImGuiCol_Button] = tab;
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_HeaderHovered] = hover;
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] = selected;
    c[ImGuiCol_Header] = tab;
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = input;
    c[ImGuiCol_TabHovered] = hover;
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = selected;
    c[ImGuiCol_TabSelectedOverline] = Gold;
    c[ImGuiCol_DockingEmptyBg] = CanvasColor;
    c[ImGuiCol_DockingPreview] = {Gold.x, Gold.y, Gold.z, 0.58f};
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = Gold;
    c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = selected;
    c[ImGuiCol_ResizeGrip] = border;
    c[ImGuiCol_DragDropTarget] = c[ImGuiCol_NavCursor] = Gold;
    c[ImGuiCol_TextSelectedBg] = {Gold.x, Gold.y, Gold.z, 0.29f};
    c[ImGuiCol_ScrollbarGrab] = border;
    c[ImGuiCol_ScrollbarGrabHovered] = hover;
    c[ImGuiCol_ScrollbarGrabActive] = selected;
    c[ImGuiCol_ModalWindowDimBg] = {0.04f, 0.03f, 0.02f, 0.70f};
}

void InitFonts(ImGuiIO& io) {
#ifdef _WIN32
    constexpr auto font = "C:/Windows/Fonts/segoeui.ttf";
#else
    constexpr auto font = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
    std::error_code error;
    if (std::filesystem::is_regular_file(font, error) && io.Fonts->AddFontFromFileTTF(font, 15.0f)) return;
    ImFontConfig config;
    config.SizePixels = 15.0f;
    io.Fonts->AddFontDefault(&config);
}

} // namespace gui
