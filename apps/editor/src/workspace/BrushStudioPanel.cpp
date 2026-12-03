#include "gui/BrushStudioPanel.h"

#include "core/BrushTipTexture.h"
#include "core/Document.h"
#include "gui/NativeAccessibility.h"
#include "gui/ThemeTokens.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <exception>
#include <utility>

namespace gui {
namespace {
constexpr const char* DialogTitle = "Brush Studio file###BrushStudioFile";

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

} // namespace

void BrushStudioPanel::SetDirectory(std::filesystem::path directory) {
    if (m_Catalog.SetDirectory(std::move(directory))) m_Preview.ClearThumbnails();
}

bool BrushStudioPanel::StorePreset(core::BrushDefinition definition) {
    const auto* saved = m_Catalog.StorePreset(std::move(definition), m_DialogError);
    if (!saved) return false;
    Pick(*saved);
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

void BrushStudioPanel::RenderLibrary(core::BrushParams& active, bool& smudgeVisible) {
    ImGui::TextUnformatted("BRUSH LIBRARY");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##FilterBrushes", "Find a brush...", m_Search.data(), m_Search.size());
    NativeAccessibleItem("Find a brush", AccessibleRole::Entry);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##BrushFamily", m_FilterFamily.empty() ? "All families" : m_FilterFamily.c_str())) {
        if (ImGui::Selectable("All families", m_FilterFamily.empty())) m_FilterFamily.clear();
        for (auto family : m_Catalog.Families()) {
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
    const auto list = m_Catalog.Matching(m_Search.data(), m_FilterFamily, m_FavoritesOnly);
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
            const bool favorite = m_Catalog.IsFavorite(brush.id);
            const auto label = brush.name + (favorite ? "  *" : "");
            draw->PushClipRect({at.x + 9, at.y + 4}, {end.x - 6, end.y - 4}, true);
            draw->AddText({at.x + 9, at.y + 4}, ImGui::GetColorU32(theme::Editor::Text), label.c_str());
            const auto view = m_Preview.Thumbnail(brush);
            const float pictureWidth = std::min(width - 17.f, float(BrushStudioPreview::ThumbnailWidth));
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
        if (const auto* saved = m_Catalog.Find(def.id)) Pick(*saved);
        m_Status = "Restored the saved recipe.";
    }
    ImGui::SameLine();
    const bool starred = m_Catalog.IsFavorite(def.id);
    if (AccessibleButton(starred ? "Unfavourite" : "Favourite"))
        m_Catalog.StoreFavorite(def.id, !starred, m_Error);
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
    m_Preview.RenderPad(def, m_Error);
}

void BrushStudioPanel::Render(bool& open, core::BrushParams& active, bool& smudgeVisible) {
    if (!open) {
        m_Preview.CancelStroke();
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
        m_Preview.CancelStroke();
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
        } else {
            m_Preview.CancelStroke();
        }
        ImGui::EndTabBar();
    }
    RenderDialog();
    ImGui::End();
}

} // namespace gui
