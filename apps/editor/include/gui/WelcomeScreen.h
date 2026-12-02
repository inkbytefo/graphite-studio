#pragma once

#include "imgui.h"
#include <filesystem>
#include <span>
#include <optional>

namespace render2d { class RasterTextures; }

namespace gui {
class BrandAssets;
struct RecentProject;

enum class WelcomeAction { None, New, Open, OpenRecent };

struct WelcomeSelection {
    WelcomeAction action = WelcomeAction::None;
    std::filesystem::path path;
    std::optional<int> preset;
};

WelcomeSelection RenderWelcomeScreen(const BrandAssets& brand, render2d::RasterTextures& textures, std::span<const RecentProject> recent, ImVec2 size, const char* newShortcut, const char* openShortcut);

} // namespace gui
