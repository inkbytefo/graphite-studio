#pragma once

#include "imgui.h"
#include <iosfwd>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace gui {

struct AccessibilityBinding {
    std::string id;
    std::string label;
    ImGuiKeyChord defaultChord;
    bool customizable = true;
};

std::optional<ImGuiKeyChord> ParseShortcut(std::string_view text);
std::string ShortcutText(ImGuiKeyChord chord);
bool NamedIconButton(const char* semanticLabel, ImVec2 size);

class AccessibilitySettings {
public:
    static constexpr int MinScale = 100, MaxScale = 150;
    int scalePercent = MinScale;
    bool alwaysShowFocus = false;

    ImGuiKeyChord Binding(const AccessibilityBinding& definition) const;
    ImGuiKeyChord Binding(std::string_view id, ImGuiKeyChord fallback) const;
    bool SetBinding(std::string_view id, ImGuiKeyChord chord, std::span<const AccessibilityBinding> definitions);
    void ResetBindings() { m_Overrides.clear(); }
    bool Read(std::istream& input, std::span<const AccessibilityBinding> definitions);
    void Write(std::ostream& output) const;

private:
    bool ValidBindings(std::span<const AccessibilityBinding> definitions) const;
    std::map<std::string, ImGuiKeyChord, std::less<>> m_Overrides;
};

} // namespace gui
