#include "gui/BrushStudioPanel.h"

#include "core/BrushTipTexture.h"
#include "core/Document.h"
#include "core/StagedFile.h"
#include "gui/NativeAccessibility.h"
#include "gui/ThemeTokens.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <fstream>
#include <numbers>
#include <ranges>
#include <set>
#include <utility>

namespace gui {
namespace {
constexpr std::size_t MaxUserPresets = 96;
constexpr const char* DialogTitle = "Brush Studio file###BrushStudioFile";
constexpr int PadWidth = 384, PadHeight = 144;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& ch : result)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return result;
}

bool IsId(std::string_view text) {
    if (text.empty() || text.size() > 64 || text.front() == '-' || text.back() == '-' ||
        text.find("--") != std::string_view::npos) return false;
    return std::ranges::all_of(text, [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    });
}

void CopyText(std::array<char, 4096>& buffer, std::string_view value) {
    buffer.fill(0);
    std::copy_n(value.begin(), std::min(value.size(), buffer.size() - 1), buffer.begin());
}

void ErrorText(const std::string& text) {
    if (text.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::Editor::TextError);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

void DrawSlider(const char* label, float& value, float min, float max, const char* fmt = "%.2f",
                float multiplier = 1.0f) {
    float shown = value * multiplier;
    ImGui::SetNextItemWidth(std::max(75.0f, ImGui::GetContentRegionAvail().x - 127.0f));
    if (ImGui::SliderFloat(label, &shown, min, max, fmt, ImGuiSliderFlags_AlwaysClamp))
        value = shown / multiplier;
    NativeAccessibleItem(VisibleLabel(label), AccessibleRole::Slider);
}

void Percent(const char* label, float& value) {
    DrawSlider(label, value, 0, 100, "%.0f%%", 100);
}

void CurveEditor(const char* label, core::PressureCurve& curve) {
    ImGui::PushID(label);
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    if (AccessibleButton("Linear", {}, "Reset pressure response to linear")) curve = core::LinearPressure;
    static constexpr const char* Input[]{ "Input 0%", "Input 33%", "Input 67%", "Input 100%" };
    for (std::size_t i = 0; i < curve.size(); ++i) Percent(Input[i], curve[i]);
    ImGui::PopID();
}

std::unique_ptr<core::Document> Paper(int width, int height, bool swatches) {
    auto doc = core::Document::Create("Brush Studio paper", width, height, {237, 226, 205, 255});
    if (!doc) return {};
    doc->history = {};
    doc->history.Suspend();
    if (!swatches) return doc;

    // Coloured swatches give Smudge and Eraser a visible starting sample; the
    // user's test strokes and every library thumbnail use the shared BrushEngine.
    constexpr std::array<std::array<unsigned char, 4>, 3> palette{{
        {78, 106, 124, 255}, {163, 84, 65, 255}, {191, 143, 61, 255}
    }};
    auto& raster = *doc->layers.Selected()->image;
    const int left = width / 9, swatchWidth = width / 12, top = height / 6, bottom = height * 5 / 6;
    for (int y = top; y < bottom; ++y) {
        for (int i = 0; i < 3; ++i) {
            const int x0 = left + i * swatchWidth;
            for (int x = x0; x < x0 + swatchWidth; ++x)
                std::copy(palette[i].begin(), palette[i].end(),
                    raster.Pixels().begin() + (std::size_t(y) * width + x) * 4);
        }
    }
    raster.Changed({left, top, 3 * swatchWidth, bottom - top});
    return doc;
}

} // namespace

void BrushStudioPanel::SetDirectory(std::filesystem::path directory) {
    if (directory == m_Directory) return;
    m_Directory = std::move(directory);
    LoadLocalLibrary();
}

void BrushStudioPanel::LoadLocalLibrary() {
    m_Favorites.clear();
    m_Presets.clear();
    m_Thumbnails.clear();
    if (m_Directory.empty()) return;
    std::error_code error;
    std::filesystem::directory_iterator it(m_Directory, std::filesystem::directory_options::skip_permission_denied, error);
    std::set<std::string> ids;
    constexpr std::size_t MaxDirectoryEntries = 512;
    std::size_t examined = 0;
    const std::filesystem::directory_iterator end;
    for (; !error && it != end && m_Presets.size() < MaxUserPresets && examined++ < MaxDirectoryEntries;
         it.increment(error)) {
        std::error_code typeError;
        if (it->is_symlink(typeError) || !it->is_regular_file(typeError) ||
            Fold(core::PathText(it->path().extension())) != ".gbrush") continue;
        std::string detail;
        auto preset = core::LoadBrush(it->path(), detail);
        if (preset && !core::FindBuiltinBrush(preset->id) && ids.insert(preset->id).second)
            m_Presets.push_back(std::move(*preset));
    }
    std::ranges::sort(m_Presets, {}, &core::BrushDefinition::name);
    std::ifstream file(m_Directory / "favorites-v1.txt", std::ios::binary);
    // A fixed line buffer also rejects an oversized or malformed preferences file.
    std::array<char, 72> line{};
    for (std::size_t i = 0; i < MaxDirectoryEntries && file.getline(line.data(), line.size()); ++i) {
        std::string id(line.data());
        if (!id.empty() && id.back() == '\r') id.pop_back();
        if (IsId(id) && Find(id)) m_Favorites.insert(std::move(id));
    }
}

bool BrushStudioPanel::StoreFavorite(const std::string& id, bool value) {
    auto next = m_Favorites;
    if (value) next.insert(id);
    else next.erase(id);
    if (!m_Directory.empty()) {
        try {
            std::filesystem::create_directories(m_Directory);
            const core::StagedFile file(m_Directory / "favorites-v1.txt");
            std::ofstream out(file.Temporary(), std::ios::binary);
            const std::set<std::string> ordered(next.begin(), next.end());
            for (const auto& favorite : ordered) out << favorite << '\n';
            out.close();
            if (!out) {
                m_Error = "Could not write brush favourites.";
                return false;
            }
            file.Publish(true);
        } catch (const std::exception&) {
            m_Error = "Could not save brush favourites.";
            return false;
        }
    }
    m_Favorites = std::move(next);
    m_Error.clear();
    return true;
}

const core::BrushDefinition* BrushStudioPanel::Find(std::string_view id) const {
    if (const auto* builtin = core::FindBuiltinBrush(id)) return builtin;
    auto found = std::ranges::find_if(m_Presets, [id](const auto& brush) { return brush.id == id; });
    return found == m_Presets.end() ? nullptr : &*found;
}

std::string BrushStudioPanel::NewId(std::string_view name) const {
    std::string slug = "user-";
    bool separator = false;
    for (char ch : Fold(name)) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            if (separator && slug.size() > 5) slug += '-';
            slug += ch;
            separator = false;
        } else {
            separator = true;
        }
        if (slug.size() >= 49) break;
    }
    if (slug.size() == 5) slug += "brush";
    auto id = slug;
    for (unsigned int i = 2; i <= 1024; ++i) {
        std::error_code error;
        const bool exists = !m_Directory.empty() &&
            std::filesystem::exists(m_Directory / (id + ".gbrush"), error);
        if (!error && !exists && !Find(id)) return id;
        id = slug + "-" + std::to_string(i);
    }
    return {};
}

bool BrushStudioPanel::StorePreset(core::BrushDefinition definition) {
    if (m_Presets.size() >= MaxUserPresets) {
        m_DialogError = "The local Brush Studio library is full.";
        return false;
    }
    if (definition.name.empty()) {
        m_DialogError = "Enter a name for the preset.";
        return false;
    }
    if (m_Directory.empty()) {
        m_DialogError = "The brush library directory is not available.";
        return false;
    }
    definition.id = NewId(definition.name);
    if (definition.id.empty()) {
        m_DialogError = "Could not assign a file name in the brush library.";
        return false;
    }
    definition.params.smudgeSource.reset();
    try {
        std::filesystem::create_directories(m_Directory);
        if (!core::SaveBrush(m_Directory / (definition.id + ".gbrush"), definition, m_DialogError)) return false;
    } catch (const std::exception&) {
        m_DialogError = "Could not save the preset to the brush library.";
        return false;
    }
    const auto insertedId = definition.id;
    m_Presets.push_back(std::move(definition));
    std::ranges::sort(m_Presets, {}, &core::BrushDefinition::name);
    Pick(*Find(insertedId));
    m_FilterFamily.clear();
    m_Search.fill(0);
    m_FavoritesOnly = false;
    m_Status = "Saved in the local brush library.";
    return true;
}

void BrushStudioPanel::Pick(const core::BrushDefinition& definition) {
    m_Draft = definition;
    m_Draft->params.smudgeSource.reset();
    m_Error.clear();
}

void BrushStudioPanel::Apply(core::BrushParams& active, bool& smudgeVisible) {
    if (!m_Draft) return;
    active = m_Draft->params;
    active.smudgeSource.reset();
    smudgeVisible = active.smudge && m_Draft->smudgeVisible;
    m_Applied = true;
    m_Status = "Using " + m_Draft->name + " on the document canvas.";
}

bool BrushStudioPanel::TakeApplied() { return std::exchange(m_Applied, false); }

void BrushStudioPanel::OpenDialog(Dialog action) {
    m_OpenDialog = true;
    m_Dialog = action;
    m_DialogError.clear();
    std::string label;
    if (action == Dialog::Duplicate && m_Draft) {
        label = m_Draft->name;
        if (label.size() <= 123) label += " copy";
    }
    CopyText(m_DialogInput, label);
}

void BrushStudioPanel::RenderDialog() {
    if (std::exchange(m_OpenDialog, false)) ImGui::OpenPopup(DialogTitle);
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({std::clamp(viewport->WorkSize.x - 30.f, 245.f, 555.f), 0}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(DialogTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

    const bool naming = m_Dialog == Dialog::Duplicate;
    const char* instructions = "Enter the full path to a .gbrush file.";
    const char* action = "Import";
    switch (m_Dialog) {
    case Dialog::Duplicate: instructions = "Save the current recipe as a named preset in your library."; action = "Save preset"; break;
    case Dialog::Export: instructions = "Choose a new .gbrush file path. The tip and grain are embedded."; action = "Export"; break;
    case Dialog::Tip: instructions = "Enter the path to a local brush-tip image. Black deposits ink."; action = "Load tip"; break;
    case Dialog::Grain: instructions = "Enter the path to a local grain image. The pattern stays fixed to the paper."; action = "Load grain"; break;
    default: break;
    }
    ImGui::TextWrapped("%s", instructions);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputTextWithHint("##BrushStudioField", naming ? "Preset name" : "Local file path",
        m_DialogInput.data(), naming ? 129 : m_DialogInput.size(),
        ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
    NativeAccessibleItem(naming ? "Brush preset name" : "Brush file path", AccessibleRole::Entry);
    ErrorText(m_DialogError);
    if (AccessibleButton(action) || enter) {
        std::string text(m_DialogInput.data());
        bool ok = false;
        if (text.empty()) {
            m_DialogError = naming ? "Enter a name." : "Enter a file path.";
        } else {
            try {
                if (naming && m_Draft) {
                    auto draft = *m_Draft;
                    draft.name = std::move(text);
                    ok = StorePreset(std::move(draft));
                } else if (!naming) {
                    auto path = core::PathFromText(text);
                    if (m_Dialog == Dialog::Import) {
                        if (auto loaded = core::LoadBrush(path, m_DialogError)) ok = StorePreset(std::move(*loaded));
                        if (ok) m_Status = "Imported the brush into the local library.";
                    } else if (m_Dialog == Dialog::Export && m_Draft) {
                        if (path.extension().empty()) path += ".gbrush";
                        ok = core::SaveBrush(path, *m_Draft, m_DialogError);
                        if (ok) m_Status = "Exported " + core::PathText(path.filename()) + ".";
                    } else if (m_Draft) {
                        auto texture = core::LoadBrushTipTexture(path, m_DialogError);
                        if (texture) {
                            auto& dest = m_Dialog == Dialog::Tip ? m_Draft->params.tipTexture
                                : m_Draft->params.dynamics.grainTexture;
                            dest = std::move(texture);
                            ok = true;
                        }
                    }
                }
            } catch (const std::exception&) {
                m_DialogError = "Could not use that file path.";
            }
        }
        if (ok) {
            m_Error.clear();
            m_Dialog = Dialog::None;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_Dialog = Dialog::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

gfx::TextureView BrushStudioPanel::Thumbnail(const core::BrushDefinition& definition) {
    if (const auto it = m_Thumbnails.find(definition.id); it != m_Thumbnails.end()) return it->second.View();
    try {
        auto doc = Paper(ThumbnailWidth, ThumbnailHeight, definition.params.smudge || definition.params.erase);
        if (!doc) return {};
        auto brush = definition.params;
        brush.smudgeSource.reset();
        brush.size = std::clamp(brush.size * .55f, 2.0f, ThumbnailHeight - 10.0f);
        // The pad offers original document-scale dynamics. Scale distance-based
        // parameters consistently for the smaller library stroke display.
        brush.dynamics.grainScale = std::max(1.0f, brush.dynamics.grainScale * .55f);
        brush.dynamics.taperStart *= .55f;
        brush.dynamics.taperEnd *= .55f;
        core::BrushEngine engine;
        const float left = (brush.smudge || brush.erase) ? ThumbnailWidth / 9.0f + 2 : 12.0f;
        if (!engine.Begin(*doc, brush, left, ThumbnailHeight * .57f, .32f)) return {};
        for (int i = 1; i <= 80; ++i) {
            const float t = i / 80.0f;
            const float x = std::lerp(left, ThumbnailWidth - 12.0f, t);
            const float y = ThumbnailHeight * .52f + std::sin(t * 2.0f * std::numbers::pi_v<float>) * 6.0f;
            engine.Continue(x, y, .22f + .78f * std::sin(t * std::numbers::pi_v<float>));
        }
        engine.End();
        const auto& pixels = doc->layers.Selected()->image->Pixels();
        gfx::Texture texture;
        if (!texture.Create(ThumbnailWidth, ThumbnailHeight, gfx::PixelFormat::Rgba, gfx::Sampling::Linear) ||
            !texture.Upload(0, 0, ThumbnailWidth, ThumbnailHeight, pixels.data(), ThumbnailWidth * 4)) return {};
        return m_Thumbnails.emplace(definition.id, std::move(texture)).first->second.View();
    } catch (const std::exception&) {
        return {};
    }
}

void BrushStudioPanel::RenderLibrary(core::BrushParams& active, bool& smudgeVisible) {
    ImGui::TextUnformatted("BRUSH LIBRARY");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##FilterBrushes", "Find a brush...", m_Search.data(), m_Search.size());
    NativeAccessibleItem("Find a brush", AccessibleRole::Entry);
    std::set<std::string_view> families;
    for (const auto& brush : core::BuiltinBrushes()) families.insert(brush.family);
    for (const auto& brush : m_Presets) families.insert(brush.family);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##BrushFamily", m_FilterFamily.empty() ? "All families" : m_FilterFamily.c_str())) {
        if (ImGui::Selectable("All families", m_FilterFamily.empty())) m_FilterFamily.clear();
        for (auto family : families) {
            const std::string label(family);
            if (ImGui::Selectable(label.c_str(), m_FilterFamily == family)) m_FilterFamily = family;
        }
        ImGui::EndCombo();
    }
    NativeAccessibleItem("Brush family", AccessibleRole::ComboBox);
    AccessibleCheckbox("Favourites only", &m_FavoritesOnly);
    if (AccessibleButton("Import .gbrush", {}, "Import a Graphite brush file")) OpenDialog(Dialog::Import);
    ImGui::Separator();
    ImGui::BeginChild("##BrushList", {0, 0}, ImGuiChildFlags_None);
    const auto query = Fold(m_Search.data());
    const auto matches = [&](const core::BrushDefinition& definition) {
        if (!m_FilterFamily.empty() && definition.family != m_FilterFamily) return false;
        if (m_FavoritesOnly && !m_Favorites.contains(definition.id)) return false;
        return query.empty() || Fold(definition.name).find(query) != std::string::npos ||
            Fold(definition.family).find(query) != std::string::npos;
    };
    std::vector<const core::BrushDefinition*> list;
    for (const auto& brush : core::BuiltinBrushes()) if (matches(brush)) list.push_back(&brush);
    for (const auto& brush : m_Presets) if (matches(brush)) list.push_back(&brush);
    constexpr float RowHeight = 62;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(list.size()), RowHeight + ImGui::GetStyle().ItemSpacing.y);
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const auto& brush = *list[i];
            ImGui::PushID(brush.id.c_str());
            const auto width = std::max(ImGui::GetContentRegionAvail().x, 100.f);
            const bool selected = m_Draft && m_Draft->id == brush.id;
            const bool clicked = ImGui::InvisibleButton("##Preset", {width, RowHeight}, ImGuiButtonFlags_EnableNav);
            const bool used = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            if (NativeAccessibleItem(brush.name, AccessibleRole::Button, true, selected) || clicked || used) Pick(brush);
            if (used) Apply(active, smudgeVisible);
            const auto at = ImGui::GetItemRectMin(), end = ImGui::GetItemRectMax();
            auto* draw = ImGui::GetWindowDrawList();
            const auto background = selected ? theme::Editor::Selected :
                (ImGui::IsItemHovered() ? theme::Editor::Hover : theme::Editor::Panel);
            draw->AddRectFilled(at, end, ImGui::GetColorU32(background), 3);
            if (selected)
                draw->AddRectFilled(at, {at.x + 2, end.y}, ImGui::GetColorU32(theme::Editor::Accent), 1);
            const bool favorite = m_Favorites.contains(brush.id);
            const auto label = brush.name + (favorite ? "  *" : "");
            draw->PushClipRect({at.x + 9, at.y + 4}, {end.x - 6, end.y - 4}, true);
            draw->AddText({at.x + 9, at.y + 4}, ImGui::GetColorU32(theme::Editor::Text), label.c_str());
            const auto view = Thumbnail(brush);
            const float pictureWidth = std::min(width - 17.f, float(ThumbnailWidth));
            if (view)
                draw->AddImage(static_cast<ImTextureID>(view.UiId()), {at.x + 9, at.y + 23},
                    {at.x + 9 + pictureWidth, at.y + 55});
            if (width > pictureWidth + 74)
                draw->AddText({at.x + pictureWidth + 16, at.y + 32},
                    ImGui::GetColorU32(theme::Editor::TextMuted), brush.family.c_str());
            draw->PopClipRect();
            ImGui::SetItemTooltip("%s | %s\nDouble-click to use brush on the canvas", brush.name.c_str(), brush.family.c_str());
            ImGui::PopID();
        }
    }
    if (list.empty()) ImGui::TextDisabled("No matching brushes.");
    ImGui::EndChild();
}

void BrushStudioPanel::ResetPad() {
    if (m_PadEngine.Active()) m_PadEngine.End(true);
    try {
        m_Pad = Paper(PadWidth, PadHeight, true);
        m_PadTextureRevision.reset();
    } catch (const std::exception&) {
        m_Pad.reset();
        m_Error = "Could not allocate the brush test pad.";
    }
}

void BrushStudioPanel::RenderPad() {
    if (!m_Pad) ResetPad();
    if (!m_Pad || !m_Draft) return;
    ImGui::TextUnformatted("TEST PAD");
    ImGui::SameLine();
    if (AccessibleButton("Clear pad")) ResetPad();
    ImGui::SameLine();
    ImGui::TextDisabled("Separate paper • never saved to your document");
    if (!m_Pad) return;
    ImGui::SetNextItemWidth(135);
    ImGui::SliderFloat("Test pressure", &m_PadPressure, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    NativeAccessibleItem("Test pressure", AccessibleRole::Slider);

    const ImVec2 size{std::max(50.0f, ImGui::GetContentRegionAvail().x), 119.0f};
    auto& raster = *m_Pad->layers.Selected()->image;
    const auto at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##BrushTestPad", size);
    NativeAccessibleItem("Independent brush test pad", AccessibleRole::Layer);
    if (m_PadEngine.Active() && ImGui::GetIO().AppFocusLost) m_PadEngine.End(true);
    const auto mouse = ImGui::GetIO().MousePos;
    const auto x = std::clamp((mouse.x - at.x) * PadWidth / size.x, 0.0f, PadWidth - .01f);
    const auto y = std::clamp((mouse.y - at.y) * PadHeight / size.y, 0.0f, PadHeight - .01f);
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        auto brush = m_Draft->params;
        brush.smudgeSource.reset();
        m_PadEngine.Begin(*m_Pad, brush, x, y, m_PadPressure);
    }
    if (m_PadEngine.Active()) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_PadEngine.Continue(x, y, m_PadPressure);
        else m_PadEngine.End();
    }
    if (!m_PadTexture.View() && !m_PadTexture.Create(PadWidth, PadHeight, gfx::PixelFormat::Rgba, gfx::Sampling::Linear)) {
        ImGui::TextDisabled("Could not create a test pad texture.");
        return;
    }
    if (!m_PadTextureRevision || *m_PadTextureRevision != raster.Revision()) {
        const auto box = m_PadTextureRevision ? raster.ChangesSince(*m_PadTextureRevision)
            : core::Rect{0, 0, PadWidth, PadHeight};
        const auto offset = (std::size_t(box.y) * PadWidth + box.x) * 4;
        if (box.Empty() || m_PadTexture.Upload(box.x, box.y, box.w, box.h,
                raster.Pixels().data() + offset, PadWidth * 4))
            m_PadTextureRevision = raster.Revision();
    }
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 bottom{at.x + size.x, at.y + size.y};
    draw->AddRectFilled(at, bottom, ImGui::GetColorU32(theme::Editor::Canvas), 3);
    draw->AddImage(static_cast<ImTextureID>(m_PadTexture.UiId()), at, bottom);
    draw->AddRect(at, bottom, ImGui::GetColorU32(theme::Editor::Border), 3);
    ImGui::SetItemTooltip("Drag to test the current recipe at its native pixel size.");
}

void BrushStudioPanel::RenderRecipe(core::BrushParams& active, bool& smudgeVisible) {
    if (!m_Draft) return;
    auto& def = *m_Draft;
    auto& brush = def.params;
    auto& dynamics = brush.dynamics;
    ImGui::TextWrapped("%s", def.name.c_str());
    ImGui::TextDisabled("%s  |  %s", def.family.c_str(), core::FindBuiltinBrush(def.id) ? "Built-in" : "Local preset");

    ImGui::PushStyleColor(ImGuiCol_Button, theme::Welcome::Primary);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::Welcome::PrimaryHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::Welcome::PrimaryPressed);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::Welcome::PrimaryText);
    const bool use = AccessibleButton("Use brush");
    ImGui::PopStyleColor(4);
    if (use) Apply(active, smudgeVisible);
    ImGui::SameLine();
    if (AccessibleButton("Reset", {}, "Restore selected brush recipe")) {
        if (const auto* saved = Find(def.id)) Pick(*saved);
        m_Status = "Restored the saved recipe.";
    }
    ImGui::SameLine();
    const bool starred = m_Favorites.contains(def.id);
    if (AccessibleButton(starred ? "Unfavourite" : "Favourite"))
        StoreFavorite(def.id, !starred);
    if (AccessibleButton("Duplicate as...", {}, "Duplicate as a named preset")) OpenDialog(Dialog::Duplicate);
    ImGui::SameLine();
    if (AccessibleButton("Export .gbrush", {}, "Export the current Graphite recipe")) OpenDialog(Dialog::Export);
    if (const auto available = ImGui::GetContentRegionAvail(); available.y > 50) {
        const auto height = std::clamp(available.y - 193.0f, 175.0f, 335.0f);
        ImGui::BeginChild("##RecipeControls", {0, height}, ImGuiChildFlags_Borders);
        if (ImGui::BeginTabBar("##BrushProperties")) {
            if (ImGui::BeginTabItem("Stroke")) {
                ImGui::SetNextItemWidth(125);
                auto tip = static_cast<int>(brush.tip);
                if (ImGui::Combo("Base shape", &tip, core::BrushTipNames, IM_ARRAYSIZE(core::BrushTipNames)))
                    brush.tip = static_cast<core::BrushTip>(tip);
                NativeAccessibleItem("Brush base shape", AccessibleRole::ComboBox);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(130);
                auto deposit = static_cast<int>(dynamics.deposit);
                if (ImGui::Combo("Deposit", &deposit, "Build-up\0Even opacity\0"))
                    dynamics.deposit = static_cast<core::BrushDeposit>(deposit);
                NativeAccessibleItem("Brush deposit mode", AccessibleRole::ComboBox);
                DrawSlider("Size", brush.size, 1, 500, "%.1f px");
                Percent("Hardness", brush.hardness);
                Percent("Opacity", brush.opacity);
                Percent("Flow", brush.flow);
                DrawSlider("Spacing", brush.spacing, 2, 200, "%.0f%%", 100);
                Percent("Smoothing", brush.smoothing);
                ImGui::SetNextItemWidth(std::max(90.0f, ImGui::GetContentRegionAvail().x - 127.0f));
                ImGui::ColorEdit4("Colour", brush.color.data(), ImGuiColorEditFlags_AlphaBar);
                const bool smudge = brush.smudge;
                if (AccessibleCheckbox("Smudge preset", &brush.smudge)) {
                    if (brush.smudge && !smudge) brush.erase = false;
                    if (!brush.smudge) def.smudgeVisible = false;
                }
                ImGui::SameLine();
                if (AccessibleCheckbox("Eraser preset", &brush.erase) && brush.erase) {
                    brush.smudge = false;
                    def.smudgeVisible = false;
                }
                if (brush.smudge) {
                    Percent("Smudge strength", brush.smudgeStrength);
                    AccessibleCheckbox("Sample visible layers", &def.smudgeVisible);
                    ImGui::SetItemTooltip("The isolated test pad has one layer. This setting is used on the main canvas.");
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Pressure & taper")) {
                AccessibleCheckbox("Pressure controls size", &brush.pressureSize);
                if (brush.pressureSize) CurveEditor("Size response", dynamics.sizeCurve);
                AccessibleCheckbox("Pressure controls opacity", &brush.pressureOpacity);
                if (brush.pressureOpacity) CurveEditor("Opacity response", dynamics.opacityCurve);
                AccessibleCheckbox("Pressure controls flow", &dynamics.pressureFlow);
                if (dynamics.pressureFlow) CurveEditor("Flow response", dynamics.flowCurve);
                ImGui::Separator();
                DrawSlider("Start taper", dynamics.taperStart, 0, 2048, "%.0f px");
                DrawSlider("End taper", dynamics.taperEnd, 0, 2048, "%.0f px");
                Percent("Taper floor", dynamics.taperFloor);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tip, grain & jitter")) {
                ImGui::TextDisabled("Moving tip");
                if (AccessibleButton("Grain tip")) brush.tipTexture = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Grain);
                ImGui::SameLine();
                if (AccessibleButton("Dry tip")) brush.tipTexture = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Dry);
                ImGui::SameLine();
                if (AccessibleButton("Open tip...")) OpenDialog(Dialog::Tip);
                ImGui::SameLine();
                if (AccessibleButton("No tip texture")) brush.tipTexture.reset();
                if (brush.tipTexture)
                    ImGui::TextDisabled("Tip stamp: %d × %d", brush.tipTexture->Width(), brush.tipTexture->Height());
                DrawSlider("Tip angle", dynamics.angle, -180, 180, "%.0f deg");
                AccessibleCheckbox("Follow stroke direction", &dynamics.followDirection);
                ImGui::Separator();
                ImGui::TextDisabled("Stationary paper grain");
                if (AccessibleButton("Grain paper")) dynamics.grainTexture = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Grain);
                ImGui::SameLine();
                if (AccessibleButton("Dry paper")) dynamics.grainTexture = core::BuiltInBrushTipTexture(core::BrushTexturePreset::Dry);
                ImGui::SameLine();
                if (AccessibleButton("Open grain...")) OpenDialog(Dialog::Grain);
                ImGui::SameLine();
                if (AccessibleButton("No grain")) dynamics.grainTexture.reset();
                if (dynamics.grainTexture) {
                    ImGui::TextDisabled("Paper pattern: %d × %d", dynamics.grainTexture->Width(), dynamics.grainTexture->Height());
                    DrawSlider("Grain period", dynamics.grainScale, 1, 4096, "%.0f px");
                    Percent("Grain depth", dynamics.grainDepth);
                }
                ImGui::Separator();
                Percent("Size jitter", dynamics.jitterSize);
                Percent("Opacity jitter", dynamics.jitterOpacity);
                DrawSlider("Angle jitter", dynamics.jitterAngle, 0, 180, "%.0f deg");
                ImGui::SetNextItemWidth(std::max(90.0f, ImGui::GetContentRegionAvail().x - 127.0f));
                ImGui::InputScalar("Random seed", ImGuiDataType_U32, &dynamics.seed);
                NativeAccessibleItem("Brush random seed", AccessibleRole::Entry);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndChild();
    }
    RenderPad();
}

void BrushStudioPanel::Render(bool& open, core::BrushParams& active, bool& smudgeVisible) {
    if (!open) {
        if (m_PadEngine.Active()) m_PadEngine.End(true);
        return;
    }
    if (!m_Draft) {
        const auto brushes = core::BuiltinBrushes();
        if (!brushes.empty()) Pick(brushes.front());
        else {
            m_Draft = core::BrushDefinition{"current", "Current brush", "Basics", active, active.smudge && smudgeVisible};
            m_Draft->params.smudgeSource.reset();
        }
    }
    ImGui::SetNextWindowSize({760, 640}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(WindowTitle, &open, ImGuiWindowFlags_NoCollapse)) {
        if (m_PadEngine.Active()) m_PadEngine.End(true);
        ImGui::End();
        return;
    }

    if (!m_Error.empty()) ErrorText(m_Error);
    else if (!m_Status.empty()) ImGui::TextWrapped("%s", m_Status.c_str());
    else ImGui::TextDisabled("Select a brush, tune its recipe, then use it on the canvas.");
    ImGui::Separator();
    const auto available = ImGui::GetContentRegionAvail();
    if (available.x >= 550) {
        const auto sidebar = std::clamp(available.x * .30f, 175.f, 270.f);
        ImGui::BeginChild("Library", {sidebar, available.y}, ImGuiChildFlags_Borders);
        RenderLibrary(active, smudgeVisible);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Recipe", {0, available.y}, ImGuiChildFlags_Borders);
        RenderRecipe(active, smudgeVisible);
        ImGui::EndChild();
    } else if (ImGui::BeginTabBar("##CompactStudio")) {
        if (ImGui::BeginTabItem("Library")) {
            RenderLibrary(active, smudgeVisible);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Recipe & test pad")) {
            RenderRecipe(active, smudgeVisible);
            ImGui::EndTabItem();
        } else if (m_PadEngine.Active()) {
            m_PadEngine.End(true);
        }
        ImGui::EndTabBar();
    }
    RenderDialog();
    ImGui::End();
}

} // namespace gui
