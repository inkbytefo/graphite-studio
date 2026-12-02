#include "gui/WelcomeScreen.h"
#include "gui/BrandAssets.h"
#include "gui/RecentProjects.h"
#include "gui/Theme.h"
#include "core/Document.h"
#include <algorithm>

namespace gui {
namespace {

bool RecentCard(const RecentProject& project, float width, float height) {
    const auto name = core::PathText(project.path.filename());
    ImGui::PushID(core::PathText(project.path).c_str());
    const auto origin = ImGui::GetCursorScreenPos();
    const bool opened = ImGui::Button((name + "###RecentProject").c_str(), {width, height});
    auto* draw = ImGui::GetWindowDrawList();
    const auto background = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
    const ImVec2 end{origin.x + width, origin.y + height};
    draw->AddRectFilled({origin.x + 1, origin.y + 1}, {end.x - 1, end.y - 1}, background, 3);
    const ImVec2 imageStart{origin.x + 5, origin.y + 5};
    const ImVec2 imageEnd{end.x - 5, end.y - 32};
    draw->AddRectFilled(imageStart, imageEnd, IM_COL32(27, 25, 22, 255));
    if (project.thumbnail) {
        const float scale = std::min((imageEnd.x - imageStart.x) / project.width,
                                     (imageEnd.y - imageStart.y) / project.height);
        const float w = project.width * scale, h = project.height * scale;
        const ImVec2 a{(imageStart.x + imageEnd.x - w) * .5f, (imageStart.y + imageEnd.y - h) * .5f};
        draw->AddImage(static_cast<ImTextureID>(project.thumbnail->Texture()), a, {a.x + w, a.y + h});
    }
    draw->PushClipRect({origin.x + 10, end.y - 29}, {end.x - 8, end.y - 1}, true);
    draw->AddText({origin.x + 11, end.y - 24}, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
    draw->PopClipRect();
    if (ImGui::IsItemFocused()) draw->AddRect(origin, end, ImGui::GetColorU32(ImGuiCol_NavCursor), 3);
    ImGui::SetItemTooltip("%s", core::PathText(project.path).c_str());
    ImGui::PopID();
    return opened;
}

} // namespace

WelcomeSelection RenderWelcomeScreen(const BrandAssets& brand, std::span<const RecentProject> recent, ImVec2 size) {
    WelcomeSelection selection;
    constexpr float MaxWidth = 1064;
    const float width = std::min(MaxWidth, size.x - 48);
    if (width < 350) return selection;
    const bool compact = size.y < 620;
    const float heroHeight = compact ? 218.0f : 310.0f;
    const float gap = compact ? 16.0f : 26.0f;
    const auto initial = ImGui::GetCursorScreenPos();
    const float left = initial.x + (size.x - width) * .5f;
    const float top = initial.y + (compact ? 16.0f : std::clamp((size.y - 525.f) * .36f, 26.f, 94.f));
    const float split = left + width * .43f;
    const float bottom = top + heroHeight;
    const float right = left + width;
    const float inset = compact ? 22.0f : 30.0f;

    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled({left, top}, {split, bottom}, IM_COL32(35, 31, 25, 255));
    brand.DrawStudy(*draw, {split, top}, {right, bottom});
    draw->AddRect({left, top}, {right, bottom}, IM_COL32(113, 92, 63, 255));
    draw->AddLine({split, top}, {split, bottom}, IM_COL32(155, 78, 41, 255), 2);
    brand.DrawMark(*draw, {left + inset, top + inset}, {left + inset + 40, top + inset + 40});
    draw->AddText(ImGui::GetFont(), compact ? 30.0f : 40.0f, {left + inset, top + inset + 55},
        IM_COL32(239, 224, 195, 255), "Graphite Studio");
    draw->AddText({split + 14, bottom - 25}, IM_COL32(251, 227, 183, 255), "Silent Orbit");

    ImGui::SetCursorScreenPos({left + inset, bottom - inset - 38});
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.85f, .72f, .52f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.94f, .82f, .61f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.77f, .64f, .45f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.10f, .08f, .06f, 1));
    if (ImGui::Button("New document", {126, 38})) selection.action = WelcomeAction::New;
    ImGui::PopStyleColor(4);
    ImGui::SameLine();
    if (ImGui::Button("Open file", {96, 38})) selection.action = WelcomeAction::Open;

    ImGui::SetCursorScreenPos({left, bottom + gap});
    ImGui::TextUnformatted("Recent projects");
    ImGui::SetCursorScreenPos({left, ImGui::GetCursorScreenPos().y + 3});
    if (recent.empty()) {
        ImGui::TextDisabled("Opened and saved projects will appear here.");
    } else {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float cardWidth = (width - 2 * spacing) / 3.0f;
        for (std::size_t i = 0; i < recent.size(); ++i) {
            if (i > 0) ImGui::SameLine(0, spacing);
            if (RecentCard(recent[i], cardWidth, compact ? 108.0f : 127.0f)) {
                selection = {WelcomeAction::OpenRecent, recent[i].path};
            }
        }
    }
    return selection;
}

} // namespace gui
