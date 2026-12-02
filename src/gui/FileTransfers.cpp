#include "gui/Workspace.h"
#include <chrono>

namespace gui {

bool Workspace::TransferState::Checkpoint(core::TransferProgress event) {
    if (event.publishing) {
        auto expected = TransferPhase::Working;
        if (!phase.compare_exchange_strong(expected, TransferPhase::Publishing)) return false;
    } else if (phase.load() != TransferPhase::Working) return false;
    percent.store(event.percent);
    return true;
}

void Workspace::TransferState::Cancel() {
    auto expected = TransferPhase::Working;
    phase.compare_exchange_strong(expected, TransferPhase::Cancelling);
}

bool Workspace::StartFileTransfer(PathMode mode, std::uint64_t tabId, const std::filesystem::path& path, bool replace) {
    if (m_Transfer) {
        Report("A save or export is already in progress.", true);
        return false;
    }
    auto* tab = FindTab(tabId);
    if (!tab) return false;
    auto& doc = *tab->document;
    try {
        TransferJob job;
        job.mode = mode;
        job.tab = tabId;
        job.path = path;
        job.state = std::make_shared<TransferState>();
        job.replace = replace;
        if (mode == PathMode::Save) {
            auto snapshot = doc.CaptureSaveSnapshot();
            job.revision = snapshot.revision;
            job.future = std::async(std::launch::async, [snapshot = std::move(snapshot), path, replace, state = job.state] {
                std::string error;
                const bool saved = core::Document::WriteSnapshot(snapshot, path, error, replace,
                    [state](core::TransferProgress event) { return state->Checkpoint(event); });
                return !saved && error.empty() ? "Could not save project." : error;
            });
        } else {
            const auto bounds = doc.layers.CanvasBounds();
            job.ppi = doc.layers.ResolutionPpi();
            auto& compositor = m_Canvas.Composite();
            if (!compositor.BeginAsyncPreview(doc.layers, std::max(bounds.w, bounds.h))) {
                Report(compositor.Error().empty() ? "Could not read export pixels."
                    : std::string(compositor.Error()), true);
                return false;
            }
            job.waitingForGpu = true;
            job.state->percent.store(10);
        }
        m_Transfer = std::move(job);
        m_ShowTransfer = true;
        return true;
    } catch (const std::exception& error) {
        Report(error.what(), true);
        return false;
    }
}

void Workspace::TickFileTransfer() {
    if (!m_Transfer) return;
    auto& job = *m_Transfer;
    std::optional<std::string> result;
    try {
        if (job.waitingForGpu) {
            auto& compositor = m_Canvas.Composite();
            if (job.state->phase.load() == TransferPhase::Cancelling) compositor.CancelAsyncPreview();
            auto preview = compositor.PollAsyncPreview();
            if (compositor.AsyncPreviewPending()) return;

            job.waitingForGpu = false;
            if (job.state->phase.load() == TransferPhase::Cancelling) result = "Operation cancelled.";
            else if (!preview) result = compositor.Error().empty() ? "Could not read export pixels."
                : std::string(compositor.Error());
            else job.future = std::async(std::launch::async, [preview = std::move(*preview), ppi = job.ppi,
                    path = job.path, replace = job.replace, state = job.state]() mutable {
                std::string error;
                const bool written = core::WriteCompositeFile(std::move(preview), ppi, path, error, replace,
                    [state](core::TransferProgress event) { return state->Checkpoint(event); });
                return !written && error.empty() ? "Could not export image." : error;
            });
        }
        if (!result && job.future.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
            result = job.future.get();
    } catch (const std::exception& error) {
        if (job.waitingForGpu) {
            auto& compositor = m_Canvas.Composite();
            compositor.CancelAsyncPreview();
            compositor.PollAsyncPreview();
        }
        result = error.what();
        if (result->empty()) result = "File operation failed.";
    }
    if (result) FinishFileTransfer(std::move(*result));
}

void Workspace::FinishFileTransfer(std::string error) {
    auto job = std::move(*m_Transfer);
    m_Transfer.reset();
    const bool save = job.mode == PathMode::Save;
    const bool close = save && m_SaveThenClose == job.tab;
    if (close) m_SaveThenClose = 0;
    if (!error.empty()) {
        if (close) m_QuitRequested = false;
        Report(std::move(error), job.state->phase.load() != TransferPhase::Cancelling);
        return;
    }
    if (save) {
        if (auto* tab = FindTab(job.tab)) {
            auto& doc = *tab->document;
            doc.RecordSnapshotSave(std::move(job.path), job.revision);
            if (doc.Dirty()) {
                if (close) m_QuitRequested = false;
                Report("Saved the captured revision. Newer changes are still unsaved.");
                return;
            }
            RemoveCheckpoint(*tab);
            m_Recent.Remember(doc.Path(), doc.layers, m_Canvas.Composite());
            Report("Project saved: " + core::PathText(doc.Path().filename()));
            if (close) Close(job.tab);
            return;
        }
    }
    Report((save ? "Project saved: " : "Image exported: ") + core::PathText(job.path.filename()));
}

void Workspace::RenderNativeOverwrite() {
    constexpr auto title = "Replace existing file?";
    if (std::exchange(m_ShowNativeOverwrite, false) && m_NativeOverwrite) ImGui::OpenPopup(title);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (m_NativeOverwrite) {
        ImGui::TextWrapped("Replace %s?", core::PathText(m_NativeOverwrite->path.filename()).c_str());
        if (ImGui::Button("Replace file")) {
            m_PathJob = std::exchange(m_NativeOverwrite, {});
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (m_NativeOverwrite && m_SaveThenClose == m_NativeOverwrite->tab) {
                m_SaveThenClose = 0;
                m_QuitRequested = false;
            }
            m_NativeOverwrite.reset();
            ImGui::CloseCurrentPopup();
        }
    } else ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Workspace::RenderFileTransfer() {
    constexpr auto title = "File operation";
    if (std::exchange(m_ShowTransfer, false) && m_Transfer) ImGui::OpenPopup(title);
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (!m_Transfer) {
        ImGui::CloseCurrentPopup();
    } else {
        const auto& job = *m_Transfer;
        const auto phase = job.state->phase.load();
        const int percent = job.state->percent.load();
        ImGui::Text("%s", job.mode == PathMode::Save ? "Saving project" : "Exporting image");
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 320.0f);
        ImGui::TextUnformatted(core::PathText(job.path.filename()).c_str());
        ImGui::PopTextWrapPos();
        ImGui::ProgressBar(percent / 100.0f, {320, 0});
        ImGui::TextUnformatted(phase == TransferPhase::Cancelling ? "Cancelling before publication..." :
            phase == TransferPhase::Publishing ? "Publishing completed output..." :
            job.waitingForGpu ? "Reading pixels from OpenGL..." : "Preparing output...");
        ImGui::BeginDisabled(phase != TransferPhase::Working);
        const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
        ImGui::EndDisabled();
        if (cancel) job.state->Cancel();
    }
    ImGui::EndPopup();
}

} // namespace gui
