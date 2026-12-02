#include "gui/Accessibility.h"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <istream>
#include <ostream>
#include <set>
#include <sstream>

namespace gui {
namespace {

constexpr auto Modifiers = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiMod_Alt | ImGuiMod_Super;

std::string Normalize(std::string_view input) {
    const auto begin = input.find_first_not_of(" \t\r");
    if (begin == std::string_view::npos) return {};
    auto result = std::string(input.substr(begin, input.find_last_not_of(" \t\r") - begin + 1));
    for (auto& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool IsBindableKey(ImGuiKey key) {
    return (key >= ImGuiKey_0 && key <= ImGuiKey_F24) ||
        (key >= ImGuiKey_Apostrophe && key <= ImGuiKey_GraveAccent) ||
        (key >= ImGuiKey_Keypad0 && key <= ImGuiKey_KeypadEqual && key != ImGuiKey_KeypadEnter) ||
        key == ImGuiKey_Delete || key == ImGuiKey_Backspace || key == ImGuiKey_Insert;
}

bool IsAssignable(ImGuiKeyChord chord) {
    if (!chord) return true;
    const auto key = static_cast<ImGuiKey>(chord & ~Modifiers);
    if (!IsBindableKey(key)) return false;
    // Never steal window management on platforms where our app receives these chords.
    return !((chord & ImGuiMod_Alt) && key == ImGuiKey_F4) &&
        !((chord & ImGuiMod_Super) && key == ImGuiKey_Q);
}

} // namespace

std::optional<ImGuiKeyChord> ParseShortcut(std::string_view input) {
    if (Normalize(input) == "none") return ImGuiKeyChord{0};
    ImGuiKeyChord chord = 0;
    while (true) {
        const auto split = input.find('+');
        const auto token = Normalize(input.substr(0, split));
        if (split == std::string_view::npos) {
            for (int code = ImGuiKey_NamedKey_BEGIN; code < ImGuiKey_NamedKey_END; ++code) {
                const auto key = static_cast<ImGuiKey>(code);
                if (IsBindableKey(key) && Normalize(ImGui::GetKeyName(key)) == token) return chord | key;
            }
            return {};
        }
        const ImGuiKeyChord modifier = token == "ctrl" ? ImGuiMod_Ctrl : token == "shift" ? ImGuiMod_Shift :
            token == "alt" ? ImGuiMod_Alt : token == "super" ? ImGuiMod_Super : 0;
        if (!modifier || (chord & modifier)) return {};
        chord |= modifier;
        input.remove_prefix(split + 1);
    }
}

std::string ShortcutText(ImGuiKeyChord chord) {
    if (!chord) return "None";
    std::string result;
    if (chord & ImGuiMod_Ctrl) result += "Ctrl+";
    if (chord & ImGuiMod_Shift) result += "Shift+";
    if (chord & ImGuiMod_Alt) result += "Alt+";
    if (chord & ImGuiMod_Super) result += "Super+";
    result += ImGui::GetKeyName(static_cast<ImGuiKey>(chord & ~Modifiers));
    return result;
}

bool NamedIconButton(const char* semanticLabel, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
    const bool activated = ImGui::Button(semanticLabel, size);
    ImGui::PopStyleColor();
    return activated;
}

ImGuiKeyChord AccessibilitySettings::Binding(const AccessibilityBinding& definition) const {
    return Binding(definition.id, definition.defaultChord);
}

ImGuiKeyChord AccessibilitySettings::Binding(std::string_view id, ImGuiKeyChord fallback) const {
    const auto it = m_Overrides.find(id);
    return it == m_Overrides.end() ? fallback : it->second;
}

bool AccessibilitySettings::ValidBindings(std::span<const AccessibilityBinding> definitions) const {
    std::set<ImGuiKeyChord> used;
    for (const auto& definition : definitions) {
        const auto chord = Binding(definition);
        if (chord && !used.insert(chord).second) return false;
    }
    return true;
}

bool AccessibilitySettings::SetBinding(std::string_view id, ImGuiKeyChord chord,
    std::span<const AccessibilityBinding> definitions) {
    const auto found = std::ranges::find_if(definitions, [&](const auto& d) { return d.id == id; });
    if (found == definitions.end() || !found->customizable || !IsAssignable(chord)) return false;
    auto next = *this;
    if (chord == found->defaultChord) next.m_Overrides.erase(found->id);
    else next.m_Overrides[found->id] = chord;
    if (!next.ValidBindings(definitions)) return false;
    *this = std::move(next);
    return true;
}

bool AccessibilitySettings::Read(std::istream& input, std::span<const AccessibilityBinding> definitions) {
    AccessibilitySettings next;
    std::string line;
    if (!std::getline(input, line) || line != "graphite-accessibility-v1") return false;
    std::set<std::string> seenBindings;
    bool seenScale = false, seenFocus = false;
    while (std::getline(input, line)) {
        if (line.size() > 2048) return false;
        if (line.empty()) continue;
        std::istringstream row(line);
        std::string type, extra;
        if (!(row >> type)) return false;
        if (type == "scale") {
            if (seenScale || !(row >> next.scalePercent) || (row >> extra) ||
                next.scalePercent < MinScale || next.scalePercent > MaxScale) return false;
            seenScale = true;
        } else if (type == "focus") {
            int enabled = 0;
            if (seenFocus || !(row >> enabled) || (row >> extra) || (enabled != 0 && enabled != 1)) return false;
            seenFocus = true;
            next.alwaysShowFocus = enabled != 0;
        } else if (type == "bind") {
            std::string id, text;
            if (!(row >> std::quoted(id) >> std::quoted(text)) || (row >> extra) || !seenBindings.insert(id).second) return false;
            const auto found = std::ranges::find_if(definitions, [&](const auto& d) { return d.id == id; });
            if (found == definitions.end()) continue;
            const auto chord = ParseShortcut(text);
            if (!found->customizable || !chord || !IsAssignable(*chord)) return false;
            next.m_Overrides[id] = *chord;
        } else return false;
    }
    if (input.bad() || !next.ValidBindings(definitions)) return false;
    *this = std::move(next);
    return true;
}

void AccessibilitySettings::Write(std::ostream& output) const {
    output << "graphite-accessibility-v1\nscale " << scalePercent << "\nfocus " << alwaysShowFocus << '\n';
    for (const auto& [id, chord] : m_Overrides)
        output << "bind " << std::quoted(id) << ' ' << std::quoted(ShortcutText(chord)) << '\n';
}

} // namespace gui
