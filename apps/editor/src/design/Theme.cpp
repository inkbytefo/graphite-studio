#include "gui/Theme.h"
#include <filesystem>

namespace gui {
namespace tokens = theme::Editor;
namespace {
constexpr ImVec4 Hex(unsigned v, float alpha = 1.0f) {
    return {float((v>>16)&255)/255, float((v>>8)&255)/255, float(v&255)/255, alpha};
}

struct Palette {
    unsigned canvas, panel, input, border, text, muted, accent, hover, selected, button, menu, popup;
    float frameRadius, itemGap, framePad, borderWidth, divider, fontFactor;
};
constexpr Palette Atelier{0x211D1A,0x302721,0x241C18,0x675343,0xF4DFCA,0xCCB39D,0xE3AE7A,0x594738,0x624D3B,0x47392F,0x392920,0x362B24,
    7,8,7,1,3,1};
constexpr Palette Blueprint{0x111E33,0x1A2D48,0x122137,0x4F7398,0xE3F0FC,0xA8C4DE,0x8DCCFF,0x344F71,0x2C5376,0x213957,0x172841,0x203653,
    1,5,5,1,2,1};
constexpr Palette Printroom{0xDDD0BF,0xF1E9DC,0xE7DBC9,0x9C806A,0x302721,0x695347,0x80412E,0xDEC5AA,0xD2AC90,0xEAD8C3,0xE5D7C5,0xFAF2E4,
    5,8,7,1,4,1};
constexpr Palette Signal{0x10131D,0x242B3C,0x151B2C,0x7687AC,0xFFFFFF,0xCDD7ED,0xFFDB51,0x404E6B,0x3D4A66,0x303B51,0x1C2334,0x252E41,
    3,8,8,1,4,1.07f};
static const Palette* GetPalette(WorkspaceTheme preset) {
    switch (preset) {
    case WorkspaceTheme::Atelier: return &Atelier;
    case WorkspaceTheme::Blueprint: return &Blueprint;
    case WorkspaceTheme::Printroom: return &Printroom;
    case WorkspaceTheme::Signal: return &Signal;
    default: return nullptr;
    }
}
}


void ApplyGraphiteTheme(WorkspaceTheme preset) {
    auto& style = ImGui::GetStyle();
    const auto dpi = style.FontScaleDpi;
    style = ImGuiStyle{};
    style.FontScaleDpi = dpi;
    if (preset == WorkspaceTheme::Printroom) ImGui::StyleColorsLight();
    else ImGui::StyleColorsDark();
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
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = tokens::Input;
    c[ImGuiCol_TabHovered] = tokens::Hover;
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = tokens::Selected;
    c[ImGuiCol_TabSelectedOverline] = tokens::Accent;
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
    const auto* p = GetPalette(preset);
    if (!p) return;
    style.FrameRounding = style.TabRounding = style.GrabRounding = p->frameRadius;
    style.ItemSpacing.y = p->itemGap;
    style.FramePadding.y = p->framePad;
    style.FrameBorderSize = p->borderWidth;
    style.DockingSeparatorSize = p->divider;
    style.FontScaleMain = p->fontFactor;
    const auto accent = Hex(p->accent);
    c[ImGuiCol_Text] = Hex(p->text);
    c[ImGuiCol_TextDisabled] = Hex(p->muted);
    c[ImGuiCol_WindowBg] = c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = Hex(p->panel);
    c[ImGuiCol_PopupBg] = Hex(p->popup);
    c[ImGuiCol_MenuBarBg] = Hex(p->menu);
    c[ImGuiCol_DockingEmptyBg] = Hex(p->canvas);
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = Hex(p->border);
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = Hex(p->input);
    c[ImGuiCol_Header] = c[ImGuiCol_Button] = Hex(p->button);
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = c[ImGuiCol_HeaderHovered] =
        c[ImGuiCol_TabHovered] = c[ImGuiCol_ScrollbarGrabHovered] = Hex(p->hover);
    c[ImGuiCol_FrameBgActive] = c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] = c[ImGuiCol_TabSelected] =
        c[ImGuiCol_TabDimmedSelected] = c[ImGuiCol_ScrollbarGrabActive] = Hex(p->selected);
    c[ImGuiCol_ScrollbarGrab] = c[ImGuiCol_ResizeGrip] = Hex(p->border);
    c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = Hex(p->selected);
    c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] =
        c[ImGuiCol_SliderGrabActive] = c[ImGuiCol_NavCursor] = c[ImGuiCol_DragDropTarget] = accent;
    c[ImGuiCol_DockingPreview] = Hex(p->accent, .58f);
    c[ImGuiCol_TextSelectedBg] = Hex(p->accent, .29f);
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
