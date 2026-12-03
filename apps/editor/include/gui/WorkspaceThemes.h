#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace gui {

enum class WorkspaceTheme { SilentOrbit, Atelier, Blueprint, Printroom, Signal };
constexpr std::size_t ThemeIndex(WorkspaceTheme theme) { return static_cast<std::size_t>(theme); }

struct WorkspaceThemeProfile {
    WorkspaceTheme id;
    std::string_view key;
    const char* name;
    const char* purpose;
};

inline constexpr std::array WorkspaceThemes{
    WorkspaceThemeProfile{WorkspaceTheme::SilentOrbit, "silent-orbit", "Silent Orbit", "The original graphite and gold studio."},
    WorkspaceThemeProfile{WorkspaceTheme::Atelier, "atelier", "Atelier", "Painting shelf, wide canvas and a dedicated reference dock."},
    WorkspaceThemeProfile{WorkspaceTheme::Blueprint, "blueprint", "Blueprint", "Rulers, guides and layer properties for measured work."},
    WorkspaceThemeProfile{WorkspaceTheme::Printroom, "printroom", "Printroom", "Paper-neutral interface with a separate monochrome proof."},
    WorkspaceThemeProfile{WorkspaceTheme::Signal, "signal", "Signal", "Labeled tools, distinct states and prominent keyboard focus."},
};

WorkspaceTheme ReadWorkspaceTheme(const std::filesystem::path& preference);
bool StoreWorkspaceTheme(const std::filesystem::path& preference, WorkspaceTheme theme, std::string& error);
std::filesystem::path ThemeLayoutFile(const std::filesystem::path& directory, WorkspaceTheme theme);

} // namespace gui
