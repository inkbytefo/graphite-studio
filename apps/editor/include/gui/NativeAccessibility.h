#pragma once

#include "imgui.h"
#include <string_view>

namespace gui {

enum class AccessibleRole { Button, CheckBox, Entry, MenuItem, ComboBox, Slider, Layer };

// Non-ATK builds deliberately expose no native accessibility tree.
void InitializeNativeAccessibility();
void ShutdownNativeAccessibility();
bool NativeAccessibilityAvailable();
void BeginNativeAccessibilityFrame(int windowX, int windowY, int width, int height, bool focused);
void EndNativeAccessibilityFrame();

// Register the last real ImGui item. Returns true once if a native client invokes
// the action; callers route it through the same code path as a click.
bool NativeAccessibleItem(std::string_view label, AccessibleRole role,
                          bool actionable = false, bool selected = false);

inline std::string_view VisibleLabel(std::string_view label) {
    return label.substr(0, label.find("##"));
}

inline bool AccessibleButton(const char* label, ImVec2 size = {}, const char* accessibleName = nullptr) {
    const bool clicked = ImGui::Button(label, size);
    const bool native = NativeAccessibleItem(accessibleName ? std::string_view(accessibleName) : VisibleLabel(label), AccessibleRole::Button, true);
    return clicked || native;
}

inline bool AccessibleIconButton(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
    const bool result = AccessibleButton(label, size);
    ImGui::PopStyleColor();
    return result;
}

inline bool AccessibleCheckbox(const char* label, bool* value) {
    const bool clicked = ImGui::Checkbox(label, value);
    const bool native = NativeAccessibleItem(label, AccessibleRole::CheckBox, true, *value);
    if (native && !clicked) *value = !*value;
    return clicked || native;
}

inline bool AccessibleMenuItem(const char* label, const char* shortcut = nullptr, bool selected = false,
                               bool enabled = true) {
    const bool clicked = ImGui::MenuItem(label, shortcut, selected, enabled);
    const bool native = NativeAccessibleItem(VisibleLabel(label), AccessibleRole::MenuItem, enabled, selected);
    return clicked || native;
}

} // namespace gui
