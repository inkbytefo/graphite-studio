#include "gui/Workspace.h"
#include "gfx/Device.h"
#include "gui/NativeAccessibility.h"
#include <utility>

namespace gui {
void Workspace::SetGraphicsPreferences(std::filesystem::path path, gfx::Backend preferred, bool recovered, bool overridden) {
    m_GraphicsFile = std::move(path);
    m_PreferredGraphics = preferred;
    m_GraphicsRecovered = recovered;
    m_GraphicsOverridden = overridden;
}

void Workspace::RenderGraphicsSettings() {
    constexpr auto name = "Graphics settings";
    if (std::exchange(m_ShowGraphics, false)) ImGui::OpenPopup(name);
    if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const auto active = gfx::ActiveBackend();
    ImGui::Text("Active: BGFX %.*s", int(active.size()), active.data());
    if (m_GraphicsRecovered)
        ImGui::TextUnformatted("The saved renderer could not start; BGFX Auto is active for this session.");
    if (m_GraphicsOverridden)
        ImGui::TextUnformatted("This session is using the GRAPHITE_BACKEND override.");
    const auto label = gfx::BackendLabel(m_DraftGraphics);
    if (ImGui::BeginCombo("Backend at next launch", label.data())) {
        const auto option = [&](gfx::Backend backend) {
            const auto display = gfx::BackendLabel(backend);
            if (ImGui::Selectable(display.data(), m_DraftGraphics == backend)) m_DraftGraphics = backend;
        };
        option(gfx::Backend::Auto);
        for (const auto backend : gfx::AvailableBackends()) option(backend);
        ImGui::EndCombo();
    }
    ImGui::TextUnformatted("Save open documents before closing and reopening Graphite Studio.");
    if (!m_GraphicsError.empty()) ImGui::TextUnformatted(m_GraphicsError.c_str());
    ImGui::BeginDisabled(m_GraphicsFile.empty());
    const bool save = ImGui::Button("Save preference");
    ImGui::EndDisabled();
    if (save && gfx::StorePreference(m_GraphicsFile, m_DraftGraphics, m_GraphicsError)) {
        m_PreferredGraphics = m_DraftGraphics;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_GraphicsError.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
}
