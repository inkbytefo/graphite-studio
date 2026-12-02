#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include <algorithm>
#include <random>

namespace gui {
namespace fs = std::filesystem;
namespace {
std::string FileLabel(std::string text) {
    for (auto& c : text) {
        if (static_cast<unsigned char>(c) < 32 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos) c = '_';
    }
    if (text.size() > 64) text = "Document";
    return text.empty() ? "Document" : text;
}
}

void Workspace::EnableRecovery(const fs::path& directory) {
    std::error_code error;
    fs::create_directories(directory, error);
    if (error) return;
#ifndef _WIN32
    fs::permissions(directory, fs::perms::owner_all, fs::perm_options::replace, error);
    if (error) return;
#endif
    m_RecoveryDirectory = directory;
    std::random_device random;
    m_RecoveryPrefix = "editor-" + std::to_string(random()) + "-" + std::to_string(random()) + "-";
    ScanRecovery();
    m_ShowRecovery = !m_RecoveryFiles.empty();
}

void Workspace::ScanRecovery() {
    m_RecoveryFiles.clear();
    if (m_RecoveryDirectory.empty()) return;
    std::error_code error;
    for (fs::directory_iterator it(m_RecoveryDirectory, error), end; !error && it != end; it.increment(error)) {
        const auto& path = it->path();
        if (it->symlink_status(error).type() != fs::file_type::regular || path.extension() != ".gsp") continue;
        if (std::any_of(m_Tabs.begin(), m_Tabs.end(), [&](const Tab& tab) { return tab.checkpoint == path; })) continue;
        const auto date = it->last_write_time(error);
        if (!error) m_RecoveryFiles.push_back({path, date});
        error.clear();
    }
    std::sort(m_RecoveryFiles.begin(), m_RecoveryFiles.end(), [](const auto& a, const auto& b) { return a.date > b.date; });
}

void Workspace::RemoveCheckpoint(Tab& tab) {
    if (m_RecoveryWrite && m_RecoveryWrite->tab == tab.id) m_RecoveryWrite->writer->Cancel();
    if (tab.checkpoint.empty()) return;
    std::error_code error;
    fs::remove(tab.checkpoint, error);
    if (!error) tab.checkpoint.clear();
    tab.savedCheckpoint = 0;
}

void Workspace::TickRecovery() {
    if (m_RecoveryWrite) {
        auto& work = *m_RecoveryWrite;
        auto* tab = FindTab(work.tab);
        std::string error;
        const bool stillNeeded = tab && tab->document->Dirty() && tab->checkpoint == work.checkpoint;
        using enum core::RecoveryWrite::Result;
        const auto result = work.writer->Poll(stillNeeded, error);
        if (result == Pending) return;
        if (result == Published && tab) tab->savedCheckpoint = work.revision;
        if (result == Failed) Report("Recovery snapshot failed. " + error, true);
        m_RecoveryWrite.reset();
    }
    if (m_RecoveryDirectory.empty() || m_QuitRequested || m_Transfer) return;
    if (!m_RecoveryJob.empty()) {
        const auto path = std::exchange(m_RecoveryJob, {});
        std::string error;
        if (auto document = core::Document::Recover(path, error)) {
            Add(std::move(document));
            Report("Recovered a copy. Save it as a project to keep your changes.");
        } else {
            Report(error, true);
        }
    }
    if (m_Canvas.Busy() || m_Property.layer) return;
    const double now = ImGui::GetTime();
    for (auto& tab : m_Tabs) {
        const auto& doc = *tab.document;
        if (!doc.Dirty()) {
            RemoveCheckpoint(tab);
            continue;
        }
        if (now < tab.recoveryDue || tab.savedCheckpoint == doc.history.CurrentRevision()) continue;
        tab.recoveryDue = now + 20.0;
        if (tab.checkpoint.empty()) {
            tab.checkpoint = m_RecoveryDirectory / (core::PathFromText(FileLabel(doc.Name()) + "-" + m_RecoveryPrefix + std::to_string(tab.id) + ".gsp"));
        }
        try {
            auto snapshot = doc.CaptureSaveSnapshot();
            const auto revision = snapshot.revision;
            m_RecoveryWrite.emplace(RecoveryWork{std::make_unique<core::RecoveryWrite>(tab.checkpoint,
                std::move(snapshot)), tab.checkpoint, tab.id, revision});
        } catch (const std::exception& error) {
            Report("Recovery snapshot failed. " + std::string(error.what()), true);
        }
        break;
    }
}

void Workspace::RenderRecovery() {
    if (std::exchange(m_ShowRecovery, false)) ImGui::OpenPopup("Recover documents");
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({510, 0}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Recover documents", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (m_RecoveryFiles.empty()) ImGui::TextDisabled("No recovery snapshots.");
    else {
        ImGui::TextWrapped("Open a snapshot as an unsaved copy. Save the copy to a location you choose.");
        ImGui::BeginChild("##RecoveryFiles", {0, std::min(250.0f, 36.0f * m_RecoveryFiles.size())});
        for (int i = 0; i < static_cast<int>(m_RecoveryFiles.size()); ++i) {
            ImGui::PushID(i);
            const auto& file = m_RecoveryFiles[i];
            if (ImGui::Selectable(core::PathText(file.path.filename()).c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups) &&
                m_Tabs.size() < 8) {
                m_RecoveryJob = file.path;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    if (AccessibleButton("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace gui
