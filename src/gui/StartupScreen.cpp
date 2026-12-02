#include "gui/StartupScreen.h"
#include "gui/BrandAssets.h"
#include <algorithm>

namespace gui {

void DrawStartupScreen(const BrandAssets& brand, float progress) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto center = viewport->GetCenter();
    constexpr float height = 480.0f, panel = 344.0f;
    constexpr float width = panel + height * 1.5f;
    const float scale = std::min({1.0f, viewport->Size.x * .94f / width, viewport->Size.y * .9f / height});
    const auto point = [&](float x, float y) {
        return ImVec2{center.x + (x - width * .5f) * scale, center.y + (y - height * .5f) * scale};
    };
    constexpr auto paper = IM_COL32(231, 215, 184, 255);
    constexpr auto ink = IM_COL32(33, 29, 24, 255);
    constexpr auto secondary = IM_COL32(95, 74, 54, 255);
    constexpr auto copper = IM_COL32(155, 78, 41, 255);
    constexpr auto rule = IM_COL32(169, 147, 114, 255);
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(point(4, 5), point(width + 10, height + 12), IM_COL32(11, 10, 9, 255));
    draw->AddRectFilled(point(0, 0), point(panel, height), paper);
    brand.DrawStudy(*draw, point(panel, 0), point(width, height));
    draw->AddLine(point(panel, 0), point(panel, height), copper, 2 * scale);

    brand.DrawMark(*draw, point(34, 33), point(94, 93));
    draw->AddLine(point(38, 117), point(306, 117), rule, scale);
    draw->AddLine(point(38, 117), point(91, 117), copper, 2 * scale);
    auto* font = ImGui::GetFont();
    draw->AddText(font, 51 * scale, point(35, 147), ink, "Graphite");
    draw->AddText(font, 51 * scale, point(35, 198), ink, "Studio");
    draw->AddText(font, 16 * scale, point(38, 274), secondary, "Silent Orbit");

    draw->AddLine(point(38, 378), point(306, 378), rule, scale);
    const float position = std::clamp(progress, 0.0f, 1.0f);
    const float segment = 38 + (268 - 42) * position;
    draw->AddLine(point(segment, 378), point(segment + 42, 378), copper, 2 * scale);
    draw->AddText(font, 15 * scale, point(38, 400), ink, "Starting editor");
    draw->AddText(font, 13 * scale, point(38, 425), secondary, "Esc to skip");
    draw->AddRect(point(0, 0), point(width, height), IM_COL32(109, 79, 50, 255), 0, 0, scale);
}

void DrawStartupShade(float opacity) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto alpha = static_cast<int>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
    ImGui::GetForegroundDrawList()->AddRectFilled(viewport->Pos,
        {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y}, IM_COL32(0, 0, 0, alpha));
}

} // namespace gui
