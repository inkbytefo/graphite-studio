#include "gui/WorkspaceThemes.h"
#include "core/StagedFile.h"

#include <fstream>
#include <stdexcept>

namespace gui {

WorkspaceTheme ReadWorkspaceTheme(const std::filesystem::path& file) {
    std::ifstream in(file);
    std::array<char, 32> line{};
    if (!in.getline(line.data(), line.size())) return WorkspaceTheme::SilentOrbit;
    std::string_view key(line.data(), static_cast<std::size_t>(in.gcount() - !in.eof()));
    if (in.peek() != std::char_traits<char>::eof()) return WorkspaceTheme::SilentOrbit;
    if (!key.empty() && key.back() == '\r') key.remove_suffix(1);
    for (const auto& profile : WorkspaceThemes)
        if (profile.key == key) return profile.id;
    return WorkspaceTheme::SilentOrbit;
}

bool StoreWorkspaceTheme(const std::filesystem::path& file, WorkspaceTheme theme, std::string& error) {
    try {
        core::StagedFile staged(file);
        std::ofstream out(staged.Temporary());
        out << WorkspaceThemes.at(ThemeIndex(theme)).key << '\n';
        out.close();
        if (!out) throw std::runtime_error("Could not save the workspace theme.");
        staged.Publish(true);
        error.clear();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

std::filesystem::path ThemeLayoutFile(const std::filesystem::path& directory, WorkspaceTheme theme) {
    if (directory.empty()) return {};
    if (theme == WorkspaceTheme::SilentOrbit) return directory / "workspace-v1.ini";
    return directory / ("workspace-" + std::string(WorkspaceThemes.at(ThemeIndex(theme)).key) + "-v1.ini");
}

} // namespace gui
