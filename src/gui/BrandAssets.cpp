#include "gui/BrandAssets.h"
#include "GraphiteBrandData.h"
#include "gui/Theme.h"
#include <algorithm>
#include <iterator>

namespace gui {
namespace {
constexpr int Columns = 8;
constexpr int Cell = 64;
constexpr int IconCount = static_cast<int>(Icon::Count);
constexpr int Rows = (IconCount + Columns - 1) / Columns;
constexpr const char* Labels[]{
#define GRAPHITE_ICON(symbol, stem, label) label,
#include "icons/catalog.inc"
#undef GRAPHITE_ICON
};

core::Image Decode(const auto& bytes) {
    core::Image image;
    image.LoadFromMemory({std::begin(bytes), std::end(bytes)});
    return image;
}

void Upload(core::GLTexture& texture, const core::Image& image) {
    texture.Create();
    texture.AllocateStorage2D(1, GL_RGBA8, image.GetWidth(), image.GetHeight());
    texture.SetParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    texture.SetParameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    texture.SetParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    texture.SetParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    texture.UploadSubImage2D(0, 0, 0, image.GetWidth(), image.GetHeight(), GL_RGBA, GL_UNSIGNED_BYTE, image.GetPixels());
}

bool IsPlanned(Icon icon) {
    switch (icon) {
    case Icon::CloneStamp: case Icon::Crop: case Icon::Dodge:
    case Icon::Gradient: case Icon::HealingBrush: case Icon::HistoryBrush:
    case Icon::MagicWand: case Icon::PathSelection: case Icon::Pen:
    case Icon::Shape: case Icon::Text: return true;
    default: return false;
    }
}
}

bool BrandAssets::Init() {
    const auto atlas = Decode(brand_data::IconAtlas);
    const auto wordmark = Decode(brand_data::Wordmark);
    const auto mark = AppMark();
    if (!atlas.IsLoaded() || atlas.GetWidth() != Columns * Cell || atlas.GetHeight() != Rows * Cell ||
        !wordmark.IsLoaded() || !mark.IsLoaded()) return false;
    Upload(m_Atlas, atlas);
    Upload(m_Wordmark, wordmark);
    Upload(m_AppMark, mark);
    return true;
}

core::Image BrandAssets::AppMark() { return Decode(brand_data::AppMark); }

void BrandAssets::DrawIcon(Icon icon, ImVec2 center, float size, ImU32 tint) const {
    const int index = static_cast<int>(icon);
    const float x = float(index % Columns), y = float(index / Columns);
    const float half = size * .5f;
    ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(m_Atlas.GetId()),
        {center.x - half, center.y - half}, {center.x + half, center.y + half},
        {x / Columns, y / Rows}, {(x + 1) / Columns, (y + 1) / Rows}, tint);
}

void BrandAssets::DrawItemIcon(Icon icon, float size, ImU32 tint) const {
    if (!ImGui::IsItemVisible()) return;
    const auto first = ImGui::GetItemRectMin(), last = ImGui::GetItemRectMax();
    DrawIcon(icon, {(first.x + last.x) * .5f, (first.y + last.y) * .5f}, size, tint);
}

void BrandAssets::DrawWordmark() const {
    const float height = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y * 2.0f;
    ImGui::Image(static_cast<ImTextureID>(m_Wordmark.GetId()), {height * 204.0f / 32.0f, height});
}

void BrandAssets::RenderLibrary(bool& open) const {
    if (!open) return;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
    ImGui::SetNextWindowSize({564, 428}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Icon library", &open, ImGuiWindowFlags_NoDocking)) {
        ImGui::Image(static_cast<ImTextureID>(m_AppMark.GetId()), {38, 38});
        ImGui::SameLine();
        DrawWordmark();
        ImGui::Spacing();
        if (ImGui::BeginTable("##Icons", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5, 2});
            for (int index = 0; index < IconCount; ++index) {
                const auto icon = static_cast<Icon>(index);
                ImGui::TableNextColumn();
                ImGui::Dummy({25, 26});
                DrawItemIcon(icon, 23, ImGui::GetColorU32(IsPlanned(icon) ? Muted : Gold));
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(Labels[index]);
                if (IsPlanned(icon)) ImGui::SetItemTooltip("Planned tool");
            }
            ImGui::PopStyleVar();
            ImGui::EndTable();
        }
        ImGui::TextDisabled("Dimmed icons are for planned tools.");
    }
    ImGui::End();
}

bool StartupScreen::Init() {
    const auto study = Decode(brand_data::StartupStudy);
    const auto mark = BrandAssets::AppMark();
    if (!study.IsLoaded() || !mark.IsLoaded()) return false;
    Upload(m_Study, study);
    Upload(m_Mark, mark);
    return true;
}

void StartupScreen::Render(float progress) const {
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
    draw->AddImage(static_cast<ImTextureID>(m_Study.GetId()), point(panel, 0), point(width, height));
    draw->AddLine(point(panel, 0), point(panel, height), copper, 2 * scale);

    draw->AddImage(static_cast<ImTextureID>(m_Mark.GetId()), point(34, 33), point(94, 93));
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

} // namespace gui
