#include "gui/WorkspaceThemes.h"
#include "gui/Theme.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

void Check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char** argv) {
    using namespace gui;
    try {
        Check(argc == 2, "missing temporary root");
        const auto dir = std::filesystem::path(argv[1]) / "theme-tests-private";
        std::filesystem::create_directories(dir);
        const auto file = dir / "theme-v1.txt";
        std::filesystem::remove(file);
        Check(ReadWorkspaceTheme(file) == WorkspaceTheme::SilentOrbit, "missing preference");
        std::set<std::filesystem::path> paths;
        std::set<std::string_view> keys;
        ImGui::CreateContext();
        ApplyGraphiteTheme();
        const auto original = ImGui::GetStyle();
        Check(ThemeLayoutFile(dir, WorkspaceTheme::SilentOrbit).filename() == "workspace-v1.ini", "legacy layout file");
        for (const auto& preset : WorkspaceThemes) {
            std::string error;
            Check(keys.insert(preset.key).second, "duplicate keys");
            Check(paths.insert(ThemeLayoutFile(dir, preset.id)).second, "layouts collide");
            Check(StoreWorkspaceTheme(file, preset.id, error) && error.empty(), "save preference");
            Check(ReadWorkspaceTheme(file) == preset.id, "preference round trip");
            ApplyGraphiteTheme(preset.id);
            Check(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].w == 1, "opaque panels");
        }
        Check(keys.size() == 5, "exactly five themes");
        { std::ofstream f(file); f << "unknown\n"; }
        Check(ReadWorkspaceTheme(file) == WorkspaceTheme::SilentOrbit, "unknown preference fallback");
        { std::ofstream f(file); f << "atelier\nextra\n"; }
        Check(ReadWorkspaceTheme(file) == WorkspaceTheme::SilentOrbit, "malformed preference fallback");
        ApplyGraphiteTheme(WorkspaceTheme::Signal);
        Check(ImGui::GetStyle().FramePadding.y > original.FramePadding.y, "Signal density");
        ImGui::GetStyle().ScaleAllSizes(1.5f);
        ApplyGraphiteTheme();
        const auto& restored = ImGui::GetStyle();
        Check(restored.FramePadding.y == original.FramePadding.y, "restored density");
        for (auto i=0; i<ImGuiCol_COUNT; ++i) {
            const auto a=restored.Colors[i], b=original.Colors[i];
            Check(a.x==b.x && a.y==b.y && a.z==b.z && a.w==b.w, "restored default palette");
        }
        ImGui::DestroyContext();
        std::filesystem::remove_all(dir);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
