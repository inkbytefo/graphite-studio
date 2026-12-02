#include "gui/Accessibility.h"
#include <sstream>
#include <stdexcept>
#include <array>

using namespace gui;
void Require(bool value) { if (!value) throw std::runtime_error("Accessibility contract failed"); }

int main() {
    IMGUI_CHECKVERSION();
    auto* context = ImGui::CreateContext();
    constexpr auto Ctrl = ImGuiMod_Ctrl;
    const std::array defs{
        AccessibilityBinding{"save", "Save", Ctrl | ImGuiKey_S},
        AccessibilityBinding{"open", "Open", Ctrl | ImGuiKey_O},
        AccessibilityBinding{"alternate-redo", "Alternate redo", Ctrl | ImGuiKey_Y, false}
    };
    Require(ParseShortcut("ctrl + shift + j") == (Ctrl | ImGuiMod_Shift | ImGuiKey_J));
    Require(ParseShortcut("Alt+F6") == (ImGuiMod_Alt | ImGuiKey_F6));
    Require(!ParseShortcut("Ctrl+Ctrl+S") && !ParseShortcut("Ctrl") && !ParseShortcut("Ctrl+MouseLeft"));
    Require(ShortcutText(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_J) == "Ctrl+Shift+J");
    AccessibilitySettings prefs;
    Require(prefs.Binding(defs[0]) == (Ctrl | ImGuiKey_S));
    Require(!prefs.SetBinding("save", Ctrl | ImGuiKey_O, defs));
    Require(!prefs.SetBinding("save", Ctrl | ImGuiKey_Y, defs));
    Require(!prefs.SetBinding("save", ImGuiKey_Tab, defs));
    Require(!prefs.SetBinding("save", ImGuiMod_Alt | ImGuiKey_F4, defs));
    Require(!prefs.SetBinding("alternate-redo", Ctrl | ImGuiKey_D, defs));
    Require(prefs.SetBinding("save", Ctrl | ImGuiKey_J, defs));
    Require(prefs.Binding(defs[0]) == (Ctrl | ImGuiKey_J));
    Require(prefs.SetBinding("open", 0, defs));  // explicit disable
    Require(prefs.Binding(defs[1]) == 0);
    prefs.scalePercent = 135;
    prefs.alwaysShowFocus = true;
    std::stringstream data;
    prefs.Write(data);
    AccessibilitySettings copy;
    Require(copy.Read(data, defs));
    Require(copy.scalePercent == 135 && copy.alwaysShowFocus && copy.Binding(defs[0]) == (Ctrl | ImGuiKey_J) &&
        copy.Binding(defs[1]) == 0);
    std::stringstream unknown("graphite-accessibility-v1\nscale 220\n");
    Require(!copy.Read(unknown, defs) && copy.scalePercent == 135);
    std::stringstream invalid("graphite-accessibility-v1\nbind save Ctrl+O\n");
    Require(!copy.Read(invalid, defs) && copy.Binding(defs[0]) == (Ctrl | ImGuiKey_J));
    ImGui::DestroyContext(context);
}
