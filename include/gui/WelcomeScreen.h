#pragma once

#include "imgui.h"
#include <filesystem>
#include <span>

namespace gui {
class BrandAssets;
struct RecentProject;

enum class WelcomeAction { None, New, Open, OpenRecent };

struct WelcomeSelection {
    WelcomeAction action = WelcomeAction::None;
    std::filesystem::path path;
};

WelcomeSelection RenderWelcomeScreen(const BrandAssets& brand, std::span<const RecentProject> recent, ImVec2 size);

} // namespace gui
