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

bool Upload(gfx::Texture& texture, const core::Image& image) {
    return texture.Create(image.GetWidth(), image.GetHeight(), gfx::PixelFormat::Rgba, gfx::Sampling::Linear) &&
        texture.Upload(0, 0, image.GetWidth(), image.GetHeight(), image.GetPixels(), std::size_t(image.GetWidth()) * 4);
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
    const auto study = Decode(brand_data::StartupStudy);
    if (!atlas.IsLoaded() || atlas.GetWidth() != Columns * Cell || atlas.GetHeight() != Rows * Cell ||
        !wordmark.IsLoaded() || !mark.IsLoaded() || !study.IsLoaded()) return false;
    if (!Upload(m_Atlas, atlas) || !Upload(m_Wordmark, wordmark) || !Upload(m_AppMark, mark) ||
        !Upload(m_Study, study)) return false;
    m_StudyRatio = float(study.GetWidth()) / study.GetHeight();
    return true;
}

core::Image BrandAssets::AppMark() { return Decode(brand_data::AppMark); }

void BrandAssets::DrawIcon(Icon icon, ImVec2 center, float size, ImU32 tint) const {
    const int index = static_cast<int>(icon);
    const float x = float(index % Columns), y = float(index / Columns);
    const float half = size * .5f;
    ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(m_Atlas.UiId()),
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
    ImGui::Image(static_cast<ImTextureID>(m_Wordmark.UiId()), {height * 204.0f / 32.0f, height});
}

void BrandAssets::RenderLibrary(bool& open) const {
    if (!open) return;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
    ImGui::SetNextWindowSize({564, 428}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Icon library", &open, ImGuiWindowFlags_NoDocking)) {
        ImGui::Image(static_cast<ImTextureID>(m_AppMark.UiId()), {38, 38});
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

void BrandAssets::DrawMark(ImDrawList& draw, ImVec2 start, ImVec2 end) const {
    draw.AddImage(static_cast<ImTextureID>(m_AppMark.UiId()), start, end);
}

void BrandAssets::DrawStudy(ImDrawList& draw, ImVec2 start, ImVec2 end) const {
    if (end.x <= start.x || end.y <= start.y) return;
    const float ratio = (end.x - start.x) / (end.y - start.y);
    const float insetX = (1.0f - std::min(1.0f, ratio / m_StudyRatio)) * .5f;
    const float insetY = (1.0f - std::min(1.0f, m_StudyRatio / ratio)) * .5f;
    draw.AddImage(static_cast<ImTextureID>(m_Study.UiId()), start, end, {insetX, insetY},
        {1.0f - insetX, 1.0f - insetY});
}

} // namespace gui
