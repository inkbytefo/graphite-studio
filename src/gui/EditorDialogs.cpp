#include "gui/Workspace.h"
#include <algorithm>
#include <cctype>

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
    RenderSelectionDialogs();
}

void Workspace::RenderNew() {
    CenterModal(430);
    if (!ImGui::BeginPopupModal("New document", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    constexpr const char* presets[]{"Custom", "Full HD", "4K UHD", "A4 print", "A3 print", "Square"};
    constexpr int widths[]{0, 1920, 3840, 2480, 3508, 1080}, heights[]{0, 1080, 2160, 3508, 4960, 1080};
    ImGui::SetNextItemWidth(235);
    if (ImGui::Combo("Preset", &m_Preset, presets, IM_ARRAYSIZE(presets)) && m_Preset) {
        m_Width = widths[m_Preset]; m_Height = heights[m_Preset];
        m_Ppi = m_Preset == 3 || m_Preset == 4 ? 300 : core::LayerStack::DefaultPpi;
    }
    ImGui::SetNextItemWidth(235);
    ImGui::InputText("Name", m_NewName.data(), m_NewName.size());
    ImGui::SetNextItemWidth(235);
    if (ImGui::InputInt("Width (px)", &m_Width, 0)) m_Preset = 0;
    ImGui::SetNextItemWidth(235);
    if (ImGui::InputInt("Height (px)", &m_Height, 0)) m_Preset = 0;
    ImGui::SetNextItemWidth(235);
    ImGui::Combo("Background", &m_Background, "Transparent\0White\0Black\0");
    ImGui::SetNextItemWidth(235);
    ImGui::InputInt("Print PPI", &m_Ppi);
    const bool valid = core::Document::ValidDimensions(m_Width, m_Height) && m_NewName[0] &&
        m_Ppi >= core::LayerStack::MinPpi && m_Ppi <= core::LayerStack::MaxPpi;
    if (!valid) ImGui::TextDisabled("Use 1–8192 px per side and at most 32 Mi pixels.");
    ImGui::Separator();
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Create", {115, 0})) {
        m_Create = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderPrintSize() {
    if (std::exchange(m_ShowPrint, false)) ImGui::OpenPopup("Print size");
    CenterModal(430);
    if (!ImGui::BeginPopupModal("Print size", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (const auto* doc = Active()) {
        ImGui::Text("%d × %d pixels", doc->layers.Width(), doc->layers.Height());
        ImGui::SetNextItemWidth(135);
        ImGui::InputInt("Pixels per inch", &m_PrintPpi);
        const bool valid = m_PrintPpi >= core::LayerStack::MinPpi && m_PrintPpi <= core::LayerStack::MaxPpi;
        if (valid) {
            const double width = double(doc->layers.Width()) / m_PrintPpi, height = double(doc->layers.Height()) / m_PrintPpi;
            ImGui::Text("%.2f × %.2f in    %.1f × %.1f mm", width, height, width * 25.4, height * 25.4);
        }
        ImGui::TextDisabled("Pixel dimensions are preserved. PNG exports include the print resolution.");
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Apply")) {
            m_PrintJob = {m_Current, m_PrintPpi};
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderSelectionDialogs() {
    if (std::exchange(m_ShowColorRange, false)) ImGui::OpenPopup("Color range");
    CenterModal(390);
    if (ImGui::BeginPopupModal("Color range", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(185);
        ImGui::ColorEdit3("Color", m_RangeColor.data(), ImGuiColorEditFlags_NoInputs);
        ImGui::SliderInt("Tolerance", &m_ColorTolerance, 0, 255);
        if (ImGui::Button("Select")) {
            m_SelectionJob = {Action::ColorRange, m_Current};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (std::exchange(m_ShowFeather, false)) ImGui::OpenPopup("Feather selection");
    CenterModal(390);
    if (ImGui::BeginPopupModal("Feather selection", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SliderInt("Radius (px)", &m_FeatherRadius, 1, 128);
        if (ImGui::Button("Apply")) {
            m_SelectionJob = {Action::Feather, m_Current};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Workspace::RenderPath() {
    CenterModal(570);
    if (!ImGui::BeginPopupModal("File path", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const auto mode = m_PathMode.value_or(PathMode::Open);
    ImGui::TextUnformatted(mode == PathMode::Open ? "Open a project or image" :
        mode == PathMode::Save ? "Save a layered Graphite project" : "Export the visible composite");
    ImGui::TextDisabled("%s", mode == PathMode::Open ? "Enter the path to a local project or image." :
        mode == PathMode::Save ? "Graphite project (.gsp)" : "PNG, JPEG, BMP or TGA");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputTextWithHint("##Path", "File path", m_PathInput.data(), m_PathInput.size(),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    auto path = core::PathFromText(m_PathInput.data());
    if (mode != PathMode::Open && !path.empty() && path.extension().empty())
        path += mode == PathMode::Save ? ".gsp" : ".png";
    if (m_Overwrite != path) m_Overwrite.clear();
    if (!m_PathError.empty()) ImGui::TextWrapped("%s", m_PathError.c_str());
    if (!m_Overwrite.empty()) ImGui::TextWrapped("Replace the existing file?");
    const bool clicked = ImGui::Button(!m_Overwrite.empty() ? "Replace file" :
        mode == PathMode::Open ? "Open" : mode == PathMode::Save ? "Save" : "Export", {120, 0});
    if ((clicked || enter) && !path.empty()) {
        std::error_code error;
        if (mode != PathMode::Open && m_Overwrite.empty() && std::filesystem::exists(path, error)) {
            m_Overwrite = path;
        } else {
            m_PathJob = std::pair{mode, path};
            m_PathMode.reset();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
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
    if (ImGui::IsItemEdited()) m_PaletteIndex = 0;
    struct Result { std::string title; std::optional<Action> action; std::optional<Tool> tool; const char* key; };
    std::vector<Result> matches;
    const auto query = Lower(m_Search.data());
    for (const auto& command : CommandList())
        if (command.action != Action::Palette && Enabled(command.action) &&
            Lower(std::string(GroupName(command.group)) + " " + command.text).find(query) != std::string::npos)
            matches.push_back({command.text, command.action, {}, command.shortcut});
    for (const auto& tool : Tools)
        if (Lower(std::string(tool.name) + " tool").find(query) != std::string::npos)
            matches.push_back({std::string(tool.name) + " tool", {}, tool.tool, ImGui::GetKeyName(tool.key)});
    const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
    const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
    m_PaletteIndex = std::clamp(m_PaletteIndex + int(down) - int(up), 0, std::max(0, static_cast<int>(matches.size()) - 1));
    ImGui::BeginChild("##Matches", {0, 278});
    for (int index = 0; index < static_cast<int>(matches.size()); ++index) {
        const auto& match = matches[index];
        const bool current = index == m_PaletteIndex;
        const auto text = match.title + (match.key ? "    " + std::string(match.key) : "");
        if (ImGui::Selectable(text.c_str(), current) || (enter && current)) {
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
    if (ImGui::Button("Save", {95, 0})) {
        m_SaveClose = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Discard changes")) {
        m_Discard = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_ClosePrompt = 0;
        m_QuitRequested = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace gui
