#include "gui/StartupScreen.h"
#include "gui/BrandAssets.h"
#include "gui/ThemeTokens.h"
#include <algorithm>

namespace gui {

void DrawStartupScreen(const BrandAssets& brand, float progress) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto center = viewport->GetCenter();
    namespace tokens = theme::Splash;
    constexpr float height = tokens::Height, panel = tokens::PanelWidth;
    constexpr float width = panel + height * tokens::StudyAspect;
    const float scale = std::min({1.0f, viewport->Size.x * tokens::MaxViewportWidth / width, viewport->Size.y * tokens::MaxViewportHeight / height});
    const auto point = [&](float x, float y) {
        return ImVec2{center.x + (x - width * .5f) * scale, center.y + (y - height * .5f) * scale};
    };
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(point(4, 5), point(width + 10, height + 12), tokens::Shadow);
    draw->AddRectFilled(point(0, 0), point(panel, height), tokens::Paper);
    brand.DrawStudy(*draw, point(panel, 0), point(width, height));
    draw->AddLine(point(panel, 0), point(panel, height), tokens::Copper, 2 * scale);

    brand.DrawMark(*draw, point(34, 33), point(94, 93));
    draw->AddLine(point(38, 117), point(306, 117), tokens::Rule, scale);
    draw->AddLine(point(38, 117), point(91, 117), tokens::Copper, 2 * scale);
    auto* font = ImGui::GetFont();
    draw->AddText(font, tokens::TitleSize * scale, point(35, 147), tokens::Ink, "Graphite");
    draw->AddText(font, tokens::TitleSize * scale, point(35, 198), tokens::Ink, "Studio");
    draw->AddText(font, 16 * scale, point(38, 274), tokens::Secondary, "Silent Orbit");

    draw->AddLine(point(38, 378), point(306, 378), tokens::Rule, scale);
    const float position = std::clamp(progress, 0.0f, 1.0f);
    const float segment = 38 + (268 - 42) * position;
    draw->AddLine(point(segment, 378), point(segment + 42, 378), tokens::Copper, 2 * scale);
    draw->AddText(font, 15 * scale, point(38, 400), tokens::Ink, "Starting editor");
    draw->AddText(font, 13 * scale, point(38, 425), tokens::Secondary, "Esc to skip");
    draw->AddRect(point(0, 0), point(width, height), tokens::Border, 0, 0, scale);
}

void DrawStartupShade(float opacity) {
    const auto* viewport = ImGui::GetMainViewport();
    const auto alpha = static_cast<int>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
    ImGui::GetForegroundDrawList()->AddRectFilled(viewport->Pos,
        {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y}, IM_COL32(0, 0, 0, alpha));
}

} // namespace gui
