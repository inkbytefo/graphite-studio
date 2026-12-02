#include "gui/WelcomeScreen.h"
#include "gui/BrandAssets.h"
#include "gui/DocumentPresets.h"
#include "gui/RecentProjects.h"
#include "gui/Theme.h"
#include "core/Document.h"
#include <algorithm>

namespace gui {
namespace {

constexpr auto Ink = IM_COL32(25, 23, 20, 255);
constexpr auto Paper = IM_COL32(237, 224, 200, 255);
constexpr auto Subtle = IM_COL32(177, 163, 143, 255);
constexpr auto Line = IM_COL32(80, 69, 56, 255);

void Heading(ImVec2 point, float size, const char* text) {
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size, point, Paper, text);
}

void Arrow(ImDrawList& draw, ImVec2 point, ImU32 color) {
    draw.AddLine({point.x - 8, point.y}, {point.x, point.y}, color, 1.3f);
    draw.AddLine({point.x - 4, point.y - 4}, point, color, 1.3f);
    draw.AddLine(point, {point.x - 4, point.y + 4}, color, 1.3f);
}

bool RecentCard(const RecentProject& project, ImVec2 size) {
    const auto name = core::PathText(project.path.filename());
    const auto path = core::PathText(project.path);
    ImGui::PushID(path.c_str());
    const auto a = ImGui::GetCursorScreenPos();
    const ImVec2 b{a.x + size.x, a.y + size.y};
    const bool opened = ImGui::Button((name + "###RecentProject").c_str(), size);
    const bool highlighted = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(a, b, IM_COL32(36, 32, 27, 255), 4);
    const float caption = size.y > 200 ? 48.0f : 37.0f;
    const ImVec2 imageStart{a.x + 1, a.y + 1}, imageEnd{b.x - 1, b.y - caption};
    draw->AddRectFilled(imageStart, imageEnd, Ink, 4, ImDrawFlags_RoundCornersTop);
    if (project.thumbnail) {
        const float scale = std::min((imageEnd.x - imageStart.x - 16) / project.width,
                                     (imageEnd.y - imageStart.y - 12) / project.height);
        const ImVec2 extent{project.width * scale, project.height * scale};
        const ImVec2 start{(imageStart.x + imageEnd.x - extent.x) * .5f,
                           (imageStart.y + imageEnd.y - extent.y) * .5f};
        draw->AddImage(static_cast<ImTextureID>(project.thumbnail->Texture()), start,
            {start.x + extent.x, start.y + extent.y});
    } else {
        draw->AddText({a.x + 13, a.y + 12}, Subtle, "Preview unavailable");
    }
    const float baseline = imageEnd.y + (caption - ImGui::GetFontSize()) * .5f;
    draw->PushClipRect({a.x + 11, imageEnd.y}, {b.x - 31, b.y}, true);
    draw->AddText({a.x + 13, baseline}, Paper, name.c_str());
    draw->PopClipRect();
    Arrow(*draw, {b.x - 14, imageEnd.y + caption * .5f}, highlighted ? Paper : Subtle);
    draw->AddRect(a, b, highlighted ? ImGui::GetColorU32(Gold) : Line, 4);
    ImGui::SetItemTooltip("%s", path.c_str());
    ImGui::PopID();
    return opened;
}

bool ActionButton(const char* label, const char* shortcut, float width, bool primary) {
    const auto point = ImGui::GetCursorScreenPos();
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.88f, .76f, .57f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.96f, .84f, .65f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.79f, .65f, .45f, 1));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.13f, .10f, .07f, 1));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0.f, .5f});
    const bool clicked = ImGui::Button(label, {width, 42});
    ImGui::PopStyleVar();
    if (primary) ImGui::PopStyleColor(4);
    ImGui::GetWindowDrawList()->AddText(
        {point.x + width - ImGui::CalcTextSize(shortcut).x - 11, point.y + (42 - ImGui::GetFontSize()) * .5f},
        primary ? IM_COL32(76, 57, 35, 255) : Subtle, shortcut);
    return clicked;
}

WelcomeSelection RenderActions(const BrandAssets& brand, ImVec2 origin, float width, float artHeight, bool showArt) {
    auto* draw = ImGui::GetWindowDrawList();
    WelcomeSelection result;
    Heading(origin, 23, "Start a project");
    const float body = origin.y + 54;
    ImGui::SetCursorScreenPos({origin.x, body});
    if (ActionButton("New document", "Ctrl+N", width, true)) result.action = WelcomeAction::New;
    ImGui::SetCursorScreenPos({origin.x, body + 51});
    if (ActionButton("Open file", "Ctrl+O", width, false)) result.action = WelcomeAction::Open;
    draw->AddLine({origin.x, body + 114}, {origin.x + width, body + 114}, Line);
    draw->AddText({origin.x, body + 132}, Subtle, "Canvas presets");
    const float gap = 8.0f;
    const float buttonWidth = (width - gap) * .5f;
    for (int i = 0; i < 2; ++i) {
        const int presetIndex = i == 0 ? A4Preset : SquarePreset;
        const auto& preset = DocumentPresets[presetIndex];
        ImGui::SetCursorScreenPos({origin.x + (buttonWidth + gap) * i, body + 157});
        if (ImGui::Button(preset.label, {buttonWidth, 36})) {
            result = {WelcomeAction::New, {}, presetIndex};
        }
        ImGui::SetItemTooltip("%d × %d px · %d PPI", preset.width, preset.height, preset.ppi);
    }
    if (showArt) {
        const ImVec2 artStart{origin.x, body + 222}, artEnd{origin.x + width, body + 222 + artHeight};
        brand.DrawStudy(*draw, artStart, artEnd);
        draw->AddRect(artStart, artEnd, Line);
        draw->AddText({origin.x, artEnd.y + 9}, Subtle, "Silent Orbit");
    }
    return result;
}

WelcomeSelection RenderProjects(const BrandAssets& brand, std::span<const RecentProject> recent,
                                ImVec2 origin, float width, float height) {
    Heading(origin, 36, recent.empty() ? "Start in Graphite" : "Recent projects");
    const float top = origin.y + 64;
    if (recent.empty()) {
        auto* draw = ImGui::GetWindowDrawList();
        brand.DrawStudy(*draw, {origin.x, top}, {origin.x + width, top + height});
        draw->AddRectFilled({origin.x, top + height - 74}, {origin.x + width, top + height}, Ink);
        Heading({origin.x + 17, top + height - 63}, 20, "No recent projects");
        draw->AddText({origin.x + 17, top + height - 32}, Subtle, "Drop an image or choose Open file.");
        return {};
    }

    const float gap = 12.0f;
    const float leadWidth = recent.size() > 1 ? width * .67f : width;
    ImGui::SetCursorScreenPos({origin.x, top});
    WelcomeSelection selection;
    if (RecentCard(recent.front(), {leadWidth, height}))
        selection = {WelcomeAction::OpenRecent, recent.front().path};
    const float companionHeight = std::min(202.0f, (height - gap) * .5f);
    for (std::size_t index = 1; index < recent.size(); ++index) {
        ImGui::SetCursorScreenPos({origin.x + leadWidth + gap, top + (index - 1) * (companionHeight + gap)});
        if (RecentCard(recent[index], {width - leadWidth - gap, companionHeight}))
            selection = {WelcomeAction::OpenRecent, recent[index].path};
    }
    return selection;
}

} // namespace

WelcomeSelection RenderWelcomeScreen(const BrandAssets& brand, std::span<const RecentProject> recent, ImVec2 size) {
    const float width = std::min(1180.0f, size.x - 48.0f);
    const float rail = std::clamp(width * .24f, 210.0f, 285.0f);
    const float gap = width < 900 ? 26.0f : 54.0f;
    const float gallery = width - rail - gap;
    if (gallery <= 0 || size.y <= 0) return {};
    const bool compact = size.y < 640;
    const float top = compact ? 25.0f : std::clamp((size.y - 540.0f) * .31f, 48.0f, 100.0f);
    const float height = std::clamp(size.y - top - 102.0f, 268.0f, 434.0f);
    const ImVec2 initial = ImGui::GetCursorScreenPos();
    const ImVec2 origin{initial.x + (size.x - width) * .5f, initial.y + top};
    const ImVec2 actions{origin.x + gallery + gap, origin.y + 7};
    const float lineX = actions.x - gap * .5f;
    ImGui::GetWindowDrawList()->AddLine({lineX, origin.y}, {lineX, origin.y + 64 + height}, Line);
    const auto project = RenderProjects(brand, recent, origin, gallery, height);
    const auto action = RenderActions(brand, actions, rail, compact ? 93.0f : 142.0f, !recent.empty());
    return project.action != WelcomeAction::None ? project : action;
}

} // namespace gui
