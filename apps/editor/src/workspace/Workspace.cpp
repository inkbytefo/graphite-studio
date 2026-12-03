#include "gui/Workspace.h"
#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include "core/RasterPaint.h"
#include <algorithm>
#include <exception>

namespace gui {

void Workspace::Tick() {
    try {
        ProcessCloseRequests();
        if (m_Activate) Activate(std::exchange(m_Activate, 0));
        if (m_Tool) m_Canvas.UseTool(*std::exchange(m_Tool, {}));
        if (m_Action) Execute(*std::exchange(m_Action, {}));

        ProcessPendingEdits();
        ProcessOpenRequests();
        if (m_Canvas.TakePaintDraftRequest()) {
            FinishProperty();
            if (!m_Canvas.ApplyPaintDraft()) Report("The paint draft is invalid or the target changed.", true);
        }
        TickFileTransfer();
        TickRecovery();
        if (m_QuitRequested && !m_ClosePrompt && !m_SaveThenClose && !m_PathMode) ContinueQuit();
#ifdef GRAPHITE_LIVE_AGENT
        if (!m_Quit) TickAgent();
#endif
    } catch (const std::exception& exception) {
        Report(exception.what(), true);
    }
}

void Workspace::ProcessPendingEdits() {
    if (m_UngroupJob) {
        const auto [tab, group, revision, rasterize] = *std::exchange(m_UngroupJob, {});
        if (auto* doc = Active(); !doc || tab != m_Current || doc->layers.Revision() != revision)
            Report("The document changed. Preview the group again.", true);
        else {
            const bool applied = rasterize ? m_Canvas.Composite().RasterizeGroup(*doc, group)
                : core::commands::Ungroup(*doc, group, true);
            if (!applied) Report("Could not apply the group operation.", true);
        }
    }
    if (m_TransformJob) {
        const auto [tab, job] = *std::exchange(m_TransformJob, {});
        if (auto* doc = Active(); !doc || tab != m_Current ||
            !core::commands::SetLayerTransform(*doc, job.layer, job.x, job.y, job.affine))
            Report("Could not transform the selected layer.", true);
    }
    if (m_HistoryJump) {
        m_Canvas.EndGesture();
        FinishProperty();
        if (auto* doc = Active()) doc->history.Jump(*m_HistoryJump, doc->layers);
        m_HistoryJump.reset();
    }
    if (m_LayerDrop) {
        auto job = *std::exchange(m_LayerDrop, {});
        m_Canvas.EndGesture();
        FinishProperty();
        if (auto* doc = Active(); doc && job.tab == m_Current) {
            const auto result = core::commands::MoveLayers(*doc, job.ids, job.target);
            if (result != core::LayerTreeError::None) Report(core::LayerTreeMessage(result), true);
            else if (job.target.placement == core::LayerPlacement::Into)
                m_CollapsedGroups.erase({m_Current, job.target.target});
        }
    }
    if (std::exchange(m_Create, false)) {
        constexpr std::array<unsigned char, 4> colors[] = {{0, 0, 0, 0}, {255, 255, 255, 255}, {0, 0, 0, 255}};
        if (auto doc = core::Document::Create(m_NewName.data(), m_Width, m_Height, colors[m_Background], m_Ppi))
            Add(std::move(doc));
        else Report("Enter a document name and supported dimensions.", true);
    }
    if (m_SelectionJob) {
        const auto [action, tabId] = *std::exchange(m_SelectionJob, {});
        if (auto* tab = FindTab(tabId)) {
            auto& doc = *tab->document;
            if (action == Action::Feather) {
                if (!core::commands::FeatherSelection(doc, m_SelectionRadius))
                    Report("The feather did not produce a selection.", true);
            } else if (action == Action::ExpandSelection || action == Action::ContractSelection) {
                if (!core::commands::ResizeSelection(doc,
                    action == Action::ExpandSelection ? m_SelectionRadius : -m_SelectionRadius))
                    Report("Could not resize the selection.", true);
            } else {
                std::array<unsigned char, 3> rgb{};
                for (int i = 0; i < 3; ++i)
                    rgb[i] = static_cast<unsigned char>(std::clamp(m_RangeColor[i], 0.0f, 1.0f) * 255 + 0.5f);
                if (!core::commands::SelectColor(doc, m_Canvas.Composite().ReadPixels(doc.layers), rgb, m_ColorTolerance, m_Canvas.SelectionMode()))
                    Report("No opaque pixels matched the selected color.", true);
            }
        }
    }
    if (m_PrintJob) {
        const auto [tabId, ppi] = *std::exchange(m_PrintJob, {});
        if (auto* tab = FindTab(tabId)) core::commands::SetPrintResolution(*tab->document, ppi);
    }
}

} // namespace gui
