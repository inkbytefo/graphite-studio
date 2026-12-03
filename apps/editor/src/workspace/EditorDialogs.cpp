#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include "gui/ThemeTokens.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace gui {
namespace {

std::string Lower(std::string text) {
    for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

void CenterModal(float width) {
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({width, 0}, ImGuiCond_Appearing);
}

} // namespace

void Workspace::RenderDialogs() {
    if (std::exchange(m_ShowNew, false)) ImGui::OpenPopup("New document");
    if (std::exchange(m_ShowPath, false)) ImGui::OpenPopup("File path");
    if (std::exchange(m_ShowPalette, false)) ImGui::OpenPopup("Search commands");
    if (std::exchange(m_ShowClose, false)) ImGui::OpenPopup("Save changes?");
    RenderNew();
    RenderPath();
    RenderPalette();
    RenderClose();
    RenderRecovery();
    RenderPrintSize();
    RenderTransform();
    RenderUngroup();
    RenderSelectionDialogs();
    RenderNativeOverwrite();
    RenderFileTransfer();
}

void Workspace::SelectPreset(int preset) {
    m_Preset = preset;
    if (preset == CustomPreset) return;
    const auto& format = DocumentPresets[preset];
    m_Width = format.width;
    m_Height = format.height;
    m_Ppi = format.ppi;
}

void Workspace::RenderNew() {
    CenterModal(620);
    if (!ImGui::BeginPopupModal("New document", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const int selected = RenderDocumentPresets(m_Preset, m_Width, m_Height);
    if (selected != m_Preset) SelectPreset(selected);
    ImGui::TextDisabled("%d × %d px   ·   %d PPI", m_Width, m_Height, m_Ppi);
    ImGui::Separator();
    if (ImGui::BeginTable("##NewDocumentFields", 2)) {
        ImGui::TableSetupColumn("Document", ImGuiTableColumnFlags_WidthFixed, 324);
        ImGui::TableSetupColumn("Print size", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(202);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputText("Name", m_NewName.data(), m_NewName.size());
        NativeAccessibleItem("Name", AccessibleRole::Entry);
        ImGui::SetNextItemWidth(202);
        if (ImGui::InputInt("Width (px)", &m_Width, 0)) m_Preset = CustomPreset;
        NativeAccessibleItem("Width (px)", AccessibleRole::Entry);
        ImGui::SetNextItemWidth(202);
        if (ImGui::InputInt("Height (px)", &m_Height, 0)) m_Preset = CustomPreset;
        NativeAccessibleItem("Height (px)", AccessibleRole::Entry);
        ImGui::SetNextItemWidth(202);
        ImGui::Combo("Background", &m_Background, "Transparent\0White\0Black\0");
        NativeAccessibleItem("Background", AccessibleRole::ComboBox);
        ImGui::SetNextItemWidth(202);
        if (ImGui::InputInt("Print PPI", &m_Ppi)) m_Preset = CustomPreset;
        NativeAccessibleItem("Print PPI", AccessibleRole::Entry);
        ImGui::TableNextColumn();
        if (core::Document::ValidDimensions(m_Width, m_Height) &&
            m_Ppi >= core::LayerStack::MinPpi && m_Ppi <= core::LayerStack::MaxPpi) {
            const double inchesWide = double(m_Width) / m_Ppi;
            const double inchesHigh = double(m_Height) / m_Ppi;
            ImGui::TextDisabled("Print size");
            ImGui::Spacing();
            ImGui::Text("%.1f × %.1f mm", inchesWide * 25.4, inchesHigh * 25.4);
            ImGui::TextDisabled("%.2f × %.2f in", inchesWide, inchesHigh);
        }
        ImGui::EndTable();
    }
    const bool valid = core::Document::ValidDimensions(m_Width, m_Height) && m_NewName[0] &&
        m_Ppi >= core::LayerStack::MinPpi && m_Ppi <= core::LayerStack::MaxPpi;
    if (!valid) ImGui::TextDisabled("Use 1–8192 px per side and at most 32 Mi pixels.");
    ImGui::Separator();
    ImGui::BeginDisabled(!valid);
    if (AccessibleButton("Create", {115, 0}) || (valid && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Enter))) {
        m_Create = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SetItemTooltip("Create document (Ctrl+Enter)");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderPrintSize() {
    if (std::exchange(m_ShowPrint, false)) ImGui::OpenPopup("Print size");
    CenterModal(430);
    if (!ImGui::BeginPopupModal("Print size", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (const auto* doc = Active()) {
        ImGui::Text("%d × %d pixels", doc->layers.CanvasBounds().w, doc->layers.CanvasBounds().h);
        ImGui::SetNextItemWidth(135);
        ImGui::InputInt("Pixels per inch", &m_PrintPpi);
        const bool valid = m_PrintPpi >= core::LayerStack::MinPpi && m_PrintPpi <= core::LayerStack::MaxPpi;
        if (valid) {
            const double width = double(doc->layers.CanvasBounds().w) / m_PrintPpi, height = double(doc->layers.CanvasBounds().h) / m_PrintPpi;
            ImGui::Text("%.2f × %.2f in    %.1f × %.1f mm", width, height, width * 25.4, height * 25.4);
        }
        ImGui::TextDisabled("Pixel dimensions are preserved. PNG exports include the print resolution.");
        ImGui::BeginDisabled(!valid);
        if (AccessibleButton("Apply")) {
            m_PrintJob = {m_Current, m_PrintPpi};
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderTransform() {
    if (std::exchange(m_ShowTransform, false)) {
        ImGui::OpenPopup("Transform layer");
        m_Canvas.SetTransformPreview(m_TransformDraft);
    }
    if (!ImGui::IsPopupOpen("Transform layer")) return;
    const auto* viewport = ImGui::GetMainViewport();
    namespace tokens = theme::Editor;
    const float top = viewport->WorkSize.y < tokens::PreviewModalCompactHeight
        ? tokens::PreviewModalCompactTop : tokens::PreviewModalTop;
    ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - tokens::PreviewModalSideMargin,
        viewport->WorkPos.y + top}, ImGuiCond_Always, {1, 0});
    ImGui::SetNextWindowSize({tokens::PreviewModalWidth, 0}, ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints({0, 0},
        {tokens::PreviewModalWidth, std::max(1.0f, viewport->WorkSize.y - top - tokens::PreviewModalSideMargin)});
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, tokens::PreviewModalDim);
    const bool open = ImGui::BeginPopupModal("Transform layer", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleColor();
    if (!open) return;
    auto& draft = m_TransformDraft;
    auto& t = draft.affine;
    const auto* doc = m_TransformTab == m_Current ? Active() : nullptr;
    const auto* layer = doc ? doc->layers.Find(draft.layer) : nullptr;
    if (!layer || !layer->image || !layer->props.visible || layer->props.locked) {
        m_Canvas.SetTransformPreview({});
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    constexpr auto limit = core::Document::MaxDimension;
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    const auto field = [] { ImGui::SetNextItemWidth(145); };
    ImGui::TextDisabled("Preview only until you apply.");
    field(); ImGui::DragInt("Position X", &draft.x, 1, -limit, limit, "%d px", clamp);
    field(); ImGui::DragInt("Position Y", &draft.y, 1, -limit, limit, "%d px", clamp);
    const float preX = std::abs(t.scaleX), preY = std::abs(t.scaleY);
    float sx = preX * 100, sy = preY * 100;
    constexpr float lo = core::AffineTransform::MinScale, hi = core::AffineTransform::MaxScale;
    field(); const bool movedX = ImGui::DragFloat("Scale X", &sx, 1, lo * 100, hi * 100, "%.1f%%", clamp);
    field(); const bool movedY = ImGui::DragFloat("Scale Y", &sy, 1, lo * 100, hi * 100, "%.1f%%", clamp);
    ImGui::Checkbox("Lock proportions", &m_LockTransformRatio);
    if (movedX || movedY) {
        if (m_LockTransformRatio) {
            const float factor = std::clamp(movedX ? sx / 100 / preX : sy / 100 / preY,
                std::max(lo / preX, lo / preY), std::min(hi / preX, hi / preY));
            sx = preX * factor * 100;
            sy = preY * factor * 100;
        }
        t.scaleX = std::copysign(std::clamp(sx / 100, lo, hi), t.scaleX);
        t.scaleY = std::copysign(std::clamp(sy / 100, lo, hi), t.scaleY);
    }
    bool fx = t.scaleX < 0, fy = t.scaleY < 0;
    if (ImGui::Checkbox("Flip horizontally", &fx)) t.scaleX = -t.scaleX;
    if (ImGui::Checkbox("Flip vertically", &fy)) t.scaleY = -t.scaleY;
    field(); ImGui::DragFloat("Rotation", &t.degrees, 1, -180, 180, "%.1f degrees", clamp);
    field(); ImGui::DragFloat("Pivot X", &t.pivotX, .25f, -limit, limit, "%.1f px", clamp);
    field(); ImGui::DragFloat("Pivot Y", &t.pivotY, .25f, -limit, limit, "%.1f px", clamp);
    if (AccessibleButton("Center pivot")) {
        // Change the pivot field, with the new pivot reflected in the preview.
        t.pivotX = doc->layers.Width() * .5f;
        t.pivotY = doc->layers.Height() * .5f;
    }
    ImGui::SameLine();
    if (AccessibleButton("Reset transform")) draft = {draft.layer, 0, 0, {}};
    const bool valid = core::ValidAffine(t);
    if (valid) m_Canvas.SetTransformPreview(draft);
    ImGui::Separator();
    const bool editing = ImGui::IsAnyItemActive();
    ImGui::BeginDisabled(!valid);
    const bool apply = AccessibleButton("Apply transform") || (!editing && valid && ImGui::IsKeyPressed(ImGuiKey_Enter));
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool cancel = AccessibleButton("Cancel transform") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (apply || cancel) {
        if (apply) m_TransformJob = std::pair{m_TransformTab, draft};
        m_Canvas.SetTransformPreview({});
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void Workspace::RenderSelectionDialogs() {
    if (std::exchange(m_ShowColorRange, false)) ImGui::OpenPopup("Color range");
    CenterModal(390);
    if (ImGui::BeginPopupModal("Color range", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(185);
        ImGui::ColorEdit3("Color", m_RangeColor.data(), ImGuiColorEditFlags_NoInputs);
        ImGui::SliderInt("Tolerance", &m_ColorTolerance, 0, 255);
        auto mode = static_cast<int>(m_Canvas.SelectionMode());
        if (ImGui::Combo("Mode", &mode, core::commands::SelectionModeNames,
                         IM_ARRAYSIZE(core::commands::SelectionModeNames)))
            m_Canvas.SelectionMode() = static_cast<core::commands::SelectionMode>(mode);
        if (AccessibleButton("Select")) {
            m_SelectionJob = {Action::ColorRange, m_Current};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (m_ShowSelectionRadius) {
        m_SelectionRadiusAction = *std::exchange(m_ShowSelectionRadius, {});
        ImGui::OpenPopup("Selection radius");
    }
    CenterModal(390);
    if (ImGui::BeginPopupModal("Selection radius", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(m_SelectionRadiusAction == Action::Feather ? "Feather selection" :
            m_SelectionRadiusAction == Action::ExpandSelection ? "Expand selection" : "Contract selection");
        ImGui::SliderInt("Radius (px)", &m_SelectionRadius, 1, 128);
        if (AccessibleButton("Apply")) {
            m_SelectionJob = {m_SelectionRadiusAction, m_Current};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Workspace::RenderPath() {
    CenterModal(570);
    if (!ImGui::BeginPopupModal("File path", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const auto mode = m_PathMode.value_or(PathMode::Open);
    const bool reading = mode == PathMode::Open || mode == PathMode::ImportSvg;
    ImGui::TextUnformatted(mode == PathMode::ImportSvg ? "Import SVG as vector layer" : mode == PathMode::Open ? "Open a project or image" :
        mode == PathMode::Save ? "Save a layered Graphite project" : mode == PathMode::Svg ? "Export the active vector layer" : "Export the visible composite");
    ImGui::TextDisabled("%s", mode == PathMode::ImportSvg ? "SVG (.svg)" : mode == PathMode::Open ? "Enter the path to a local project or image." :
        mode == PathMode::Save ? "Graphite project (.gsp)" : mode == PathMode::Svg ? "SVG (.svg)" : "PNG, JPEG, BMP or TGA");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputTextWithHint("##Path", "File path", m_PathInput.data(), m_PathInput.size(),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    NativeAccessibleItem("File path", AccessibleRole::Entry);
    auto path = core::PathFromText(m_PathInput.data());
    if (!reading && !path.empty() && path.extension().empty())
        path += mode == PathMode::Save ? ".gsp" : mode == PathMode::Svg ? ".svg" : ".png";
    if (m_Overwrite != path) m_Overwrite.clear();
    if (!m_PathError.empty()) ImGui::TextWrapped("%s", m_PathError.c_str());
    if (!m_Overwrite.empty()) ImGui::TextWrapped("Replace the existing file?");
    const bool clicked = AccessibleButton(!m_Overwrite.empty() ? "Replace file" :
        mode == PathMode::Open ? "Open" : mode == PathMode::ImportSvg ? "Import" : mode == PathMode::Save ? "Save" : "Export", {120, 0});
    if ((clicked || enter) && !path.empty()) {
        std::error_code error;
        if (!reading && m_Overwrite.empty() && std::filesystem::exists(path, error)) {
            m_Overwrite = path;
        } else {
            m_PathJob = PathJob{mode, m_PathTab, std::move(path), !m_Overwrite.empty()};
            m_PathMode.reset();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_PathMode.reset();
        if (m_SaveThenClose) {
            m_SaveThenClose = 0;
            m_QuitRequested = false;
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void Workspace::RenderPalette() {
    CenterModal(540);
    if (!ImGui::BeginPopupModal("Search commands", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputTextWithHint("##Search", "Find a command…", m_Search.data(), m_Search.size(),
        ImGuiInputTextFlags_EnterReturnsTrue);
    NativeAccessibleItem("Find a command", AccessibleRole::Entry);
    if (ImGui::IsItemEdited()) m_PaletteIndex = 0;
    struct Result { std::string title; std::optional<Action> action; std::optional<Tool> tool; std::string key; };
    std::vector<Result> matches;
    const auto query = Lower(m_Search.data());
    for (const auto& command : CommandList())
        if (command.action != Action::Palette && Enabled(command.action) &&
            Lower(std::string(GroupName(command.group)) + " " + command.text).find(query) != std::string::npos)
            matches.push_back({command.text, command.action, {}, ShortcutLabel(command)});
    for (const auto& tool : Tools)
        if (Lower(std::string(tool.name) + " tool").find(query) != std::string::npos)
            matches.push_back({std::string(tool.name) + " tool", {}, tool.tool, ToolShortcutLabel(tool.name, tool.key)});
    const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
    const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
    m_PaletteIndex = std::clamp(m_PaletteIndex + int(down) - int(up), 0, std::max(0, static_cast<int>(matches.size()) - 1));
    ImGui::BeginChild("##Matches", {0, 278});
    for (int index = 0; index < static_cast<int>(matches.size()); ++index) {
        const auto& match = matches[index];
        const bool current = index == m_PaletteIndex;
        const auto text = match.title + (match.key.empty() ? "" : "    " + match.key);
        const bool clicked = ImGui::Selectable(text.c_str(), current);
        const bool native = NativeAccessibleItem(match.title, AccessibleRole::Layer, true, current);
        if (clicked || native || (enter && current)) {
            m_Action = match.action;
            m_Tool = match.tool;
            ImGui::CloseCurrentPopup();
        }
        if (current && (up || down)) ImGui::SetScrollHereY();
    }
    if (matches.empty()) ImGui::TextDisabled("No matching commands");
    ImGui::EndChild();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderClose() {
    CenterModal(430);
    if (!ImGui::BeginPopupModal("Save changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    auto* tab = FindTab(m_ClosePrompt);
    if (tab) ImGui::TextWrapped("Save your changes to %s before closing?", tab->document->Name().c_str());
    if (AccessibleButton("Save", {95, 0})) {
        m_SaveClose = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (AccessibleButton("Discard changes")) {
        m_Discard = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (AccessibleButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_ClosePrompt = 0;
        m_QuitRequested = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace gui
