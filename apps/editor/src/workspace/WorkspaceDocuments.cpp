#include "core/VectorSvg.h"
#include "gui/Workspace.h"
#include "platform/FileDialogs.h"
#include <cstdio>

namespace gui {

Workspace::Tab* Workspace::FindTab(std::uint64_t id) {
    return m_Tabs.Find(id);
}

core::Document* Workspace::Active() {
    if (auto* tab = FindTab(m_Current)) return tab->document.get();
    return nullptr;
}

const core::Document* Workspace::Active() const {
    if (const auto* tab = m_Tabs.Find(m_Current)) return tab->document.get();
    return nullptr;
}

void Workspace::Add(std::unique_ptr<core::Document> document) {
    Activate(m_Tabs.Add(std::move(document), ImGui::GetTime() + 20.0));
}

void Workspace::Activate(std::uint64_t id) {
    if (id == m_Current) return;
    m_Canvas.SetTransformPreview({});
    FinishProperty();
    auto* tab = FindTab(id);
    m_Canvas.Bind(tab ? tab->document.get() : nullptr, tab ? tab->view.get() : nullptr);
    m_Current = tab ? id : 0;
}

void Workspace::Report(std::string text, bool error) {
    m_Message = std::move(text);
    m_Error = error;
    m_MessageUntil = ImGui::GetTime() + (error ? 12.0 : 4.5);
}

void Workspace::QueueOpen(const std::filesystem::path& path) {
    if (m_Open.size() < 16) m_Open.push_back(path);
}

void Workspace::RequestQuit() { m_QuitRequested = true; }

bool Workspace::Open(const std::filesystem::path& path) {
    std::error_code errorCode;
    for (auto& tab : m_Tabs) {
        const auto& existing = tab.document->Path();
        if (!existing.empty() && std::filesystem::equivalent(existing, path, errorCode)) {
            Activate(tab.id);
            m_Recent.Remember(path, tab.document->layers, m_Canvas.Composite());
            return true;
        }
    }
    if (!m_Tabs.HasRoom()) {
        Report("Close a document before opening another. Eight tabs are available.", true);
        return false;
    }
    std::string error;
    auto document = core::Document::Open(path, error);
    if (!document) {
        Report(error, true);
        return false;
    }
    Add(std::move(document));
    m_Recent.Remember(path, Active()->layers, m_Canvas.Composite());
    Report("Opened " + core::PathText(path.filename()));
    return true;
}

void Workspace::AskPath(PathMode mode, std::uint64_t id) {
    m_PathTab = id;
    m_PathInput.fill(0);
    m_PathError.clear();
    m_Overwrite.clear();
    std::string suggested;
    if (auto* tab = FindTab(id); tab && mode != PathMode::ImportSvg) {
        if (mode == PathMode::Save && !tab->document->Path().empty())
            suggested = core::PathText(tab->document->Path());
        else
            suggested = tab->document->Name() + (mode == PathMode::Save ? ".gsp" : mode == PathMode::Svg ? ".svg" : ".png");
    }
#ifdef _WIN32
    const bool reading = mode == PathMode::Open || mode == PathMode::ImportSvg;
    const auto nativeMode = reading ? platform::DialogMode::Open :
        mode == PathMode::Save ? platform::DialogMode::Project : mode == PathMode::Svg ? platform::DialogMode::Svg : platform::DialogMode::Export;
    const auto chosen = platform::ChooseFile(nativeMode, suggested);
    if (!chosen.empty()) {
        auto path = core::PathFromText(chosen);
        std::error_code error;
        if (!reading && std::filesystem::exists(path, error)) {
            m_NativeOverwrite = PathJob{mode, id, std::move(path), true};
            m_ShowNativeOverwrite = true;
            return;
        }
        if (!error && HandlePath(mode, id, path)) return;
        if (error) Report("Could not check the output path: " + error.message(), true);
    }
    if (m_SaveThenClose) {
        m_SaveThenClose = 0;
        m_QuitRequested = false;
    }
    return;
#endif
    std::snprintf(m_PathInput.data(), m_PathInput.size(), "%s", suggested.c_str());
    m_PathMode = mode;
    m_ShowPath = true;
}

bool Workspace::HandlePath(PathMode mode, std::uint64_t id, const std::filesystem::path& path, bool replace) {
    if (mode == PathMode::Open) return Open(path);
    const auto* tab = FindTab(id);
    if (!tab) return false;
    if (mode == PathMode::ImportSvg) {
        core::SvgVectors svg;
        std::string error;
        if (!core::ReadVectorSvg(path, svg, error)) { Report(error, true); return false; }
        auto& doc = *tab->document;
        auto name = core::PathText(path.stem());
        if (name.size() > core::Document::MaxNameBytes) name = "SVG artwork";
        const auto imported = core::commands::RunBatch(doc, "Import editable SVG", [&] {
            return core::commands::AddLayer(doc,core::LayerKind::Vector,name) &&
                core::commands::SetVectors(doc,doc.layers.Selected()->id,std::move(svg.artwork));
        });
        if (imported) Report("SVG imported as a vector layer.");
        else Report("Could not import SVG on this layer stack.", true);
        return imported;
    }
    if (mode == PathMode::Svg) {
        std::string error;
        const auto exported=core::ExportSelectedVectors(tab->document->layers,path,error,replace);
        if (exported) Report("Vector layer exported: " + core::PathText(path.filename()));
        else Report(error, true);
        return exported;
    }
    if (mode == PathMode::Save) {
        for (const auto& other : m_Tabs) {
            std::error_code ignored;
            if (other.id != id && !other.document->Path().empty() &&
                std::filesystem::equivalent(path, other.document->Path(), ignored)) {
                Report("This project is already open in another tab.", true);
                return false;
            }
        }
    }
    return StartFileTransfer(mode, id, path, replace);
}

void Workspace::AskClose(std::uint64_t id) {
    if (m_Transfer) {
        Report("Wait for the current file operation to finish before closing.", true);
        return;
    }
    if (auto* tab = FindTab(id)) {
        m_Canvas.EndGesture();
        FinishProperty();
        if (!tab->document->Dirty()) Close(id);
        else {
            m_ClosePrompt = id;
            m_ShowClose = true;
        }
    }
}

void Workspace::Close(std::uint64_t id) {
    auto* tab = m_Tabs.Find(id);
    if (!tab) return;
    if (m_Current == id) Activate(m_Tabs.CloseNeighbor(id));
    RemoveCheckpoint(*tab);
    std::erase_if(m_CollapsedGroups, [id](const auto& item) { return item.first == id; });
    m_Tabs.Erase(id);
}

void Workspace::ContinueQuit() {
    if (m_Transfer) return;
    m_Canvas.EndGesture();
    FinishProperty();
    for (auto& tab : m_Tabs) {
        if (tab.document->Dirty()) {
            AskClose(tab.id);
            return;
        }
    }
    m_Quit = true;
}

void Workspace::ProcessCloseRequests() {
    if (m_ClosePrompt && !m_ShowClose && !m_Discard && !m_SaveClose && !ImGui::IsPopupOpen("Save changes?")) {
        m_ClosePrompt = 0;
        m_QuitRequested = false;
    }
    if (m_PathMode && !m_ShowPath && !ImGui::IsPopupOpen("File path")) {
        m_PathMode.reset();
        if (std::exchange(m_SaveThenClose, 0)) m_QuitRequested = false;
    }
    if (m_Discard) {
        m_Discard = false;
        Close(m_ClosePrompt);
        m_ClosePrompt = 0;
    }
    if (m_SaveClose) {
        m_SaveClose = false;
        const auto id = std::exchange(m_ClosePrompt, 0);
        if (auto* tab = FindTab(id)) {
            m_SaveThenClose = id;
            if (tab->document->Path().empty()) AskPath(PathMode::Save, id);
            else if (!HandlePath(PathMode::Save, id, tab->document->Path(), true)) {
                m_SaveThenClose = 0;
                m_QuitRequested = false;
            }
        }
    }
    if (m_CloseJob) AskClose(*std::exchange(m_CloseJob, {}));
}

void Workspace::ProcessOpenRequests() {
    if (m_PathJob) {
        const auto job = *std::exchange(m_PathJob, {});
        if (!HandlePath(job.mode, job.tab, job.path, job.replace)) {
#ifndef _WIN32
            m_PathError = m_Message;
            m_PathMode = job.mode;
            m_ShowPath = true;
#else
            if (m_SaveThenClose == job.tab) {
                m_SaveThenClose = 0;
                m_QuitRequested = false;
            }
#endif
        }
    }
    if (!m_ClosePrompt && !m_PathMode && !m_QuitRequested && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
        for (const auto& path : std::exchange(m_Open, {})) Open(path);
    }
}

} // namespace gui
