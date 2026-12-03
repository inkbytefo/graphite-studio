#include "core/RasterPaint.h"
#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include "gui/BrandAssets.h"
#include "gui/WelcomeScreen.h"
#include "gui/Theme.h"
#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include "platform/FileDialogs.h"
#include "imgui_internal.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdio>
#include <exception>

namespace gui {
namespace {

constexpr ImGuiKeyChord Ctrl = ImGuiMod_Ctrl;
constexpr ImGuiKeyChord Shift = ImGuiMod_Shift;
constexpr ImGuiKeyChord Alt = ImGuiMod_Alt;

std::optional<core::LayerDrop> AdjacentLayerDrop(const core::LayerStack& stack, bool up) {
    const auto* active = stack.Selected();
    if (!active) return {};
    const auto& ids = stack.MultiSelected();
    auto edge = active->id;
    for (const auto id : ids) {
        const auto* layer = stack.Find(id);
        if (!layer || layer->props.parent != active->props.parent) return {};
        if ((stack.Index(id) > stack.Index(edge)) == up) edge = id;
    }
    const auto* target = stack.At(stack.Sibling(edge, up ? 1 : -1));
    if (!target) return {};
    return core::LayerDrop{target->id, up ? core::LayerPlacement::Above : core::LayerPlacement::Below};
}

} // namespace

const char* Workspace::GroupName(Group group) {
    constexpr const char* names[]{"File", "Edit", "Select", "Layer", "View", "Workspace"};
    return names[static_cast<int>(group)];
}

const Workspace::Command Workspace::Commands[] = {
    {Action::New, Group::File, "New document", "Ctrl+N", Ctrl | ImGuiKey_N},
    {Action::Open, Group::File, "Open project or image", "Ctrl+O", Ctrl | ImGuiKey_O},
    {Action::Recover, Group::File, "Recover document", nullptr},
    {Action::Save, Group::File, "Save project", "Ctrl+S", Ctrl | ImGuiKey_S},
    {Action::SaveAs, Group::File, "Save project as", "Ctrl+Shift+S", Ctrl | Shift | ImGuiKey_S},
    {Action::PrintSize, Group::File, "Print size", nullptr},
    {Action::Export, Group::File, "Export image", "Ctrl+Alt+S", Ctrl | Alt | ImGuiKey_S},
    {Action::Close, Group::File, "Close document", "Ctrl+W", Ctrl | ImGuiKey_W},
    {Action::Quit, Group::File, "Quit Graphite Studio", "Ctrl+Q", Ctrl | ImGuiKey_Q},
    {Action::Undo, Group::Edit, "Undo", "Ctrl+Z", Ctrl | ImGuiKey_Z},
    {Action::Redo, Group::Edit, "Redo", "Ctrl+Shift+Z", Ctrl | Shift | ImGuiKey_Z},
    {Action::Crop, Group::Edit, "Crop canvas", nullptr},
    {Action::ResetCrop, Group::Edit, "Reveal source canvas", nullptr},
    {Action::SelectAll, Group::Select, "Select all pixels", "Ctrl+A", Ctrl | ImGuiKey_A},
    {Action::Deselect, Group::Select, "Deselect", "Ctrl+D", Ctrl | ImGuiKey_D},
    {Action::ColorRange, Group::Select, "Color range", nullptr},
    {Action::Feather, Group::Select, "Feather selection", nullptr},
    {Action::InvertSelection, Group::Select, "Invert selection", "Ctrl+Shift+I", Ctrl | Shift | ImGuiKey_I},
    {Action::ExpandSelection, Group::Select, "Expand selection", nullptr},
    {Action::ContractSelection, Group::Select, "Contract selection", nullptr},
    {Action::ClearPixels, Group::Select, "Clear selected pixels", "Delete", ImGuiKey_Delete},
    {Action::FillSelection, Group::Edit, "Fill selection", "Ctrl+Backspace", Ctrl | ImGuiKey_Backspace},
    {Action::RasterLayer, Group::Layer, "New raster layer", "Ctrl+Shift+N", Ctrl | Shift | ImGuiKey_N},
    {Action::Adjustment, Group::Layer, "New brightness / contrast adjustment", nullptr},
    {Action::Levels, Group::Layer, "New levels adjustment", nullptr},
    {Action::Curves, Group::Layer, "New curves adjustment", nullptr},
    {Action::HueSaturation, Group::Layer, "New hue / saturation adjustment", nullptr},
    {Action::BlackWhite, Group::Layer, "New black & white adjustment", nullptr},
    {Action::NewGroup, Group::Layer, "New layer group", nullptr},
    {Action::GroupLayers, Group::Layer, "Group selected layers", "Ctrl+G", Ctrl | ImGuiKey_G},
    {Action::Ungroup, Group::Layer, "Ungroup layers", "Ctrl+Shift+G", Ctrl | Shift | ImGuiKey_G},
    {Action::RasterizeGroup, Group::Layer, "Rasterize group", nullptr},
    {Action::Clip, Group::Layer, "Create clipping mask", nullptr},
    {Action::Unclip, Group::Layer, "Release clipping mask", nullptr},
    {Action::MoveOut, Group::Layer, "Move layer out of group", nullptr},
    {Action::TransformLayer, Group::Layer, "Transform layer", "Ctrl+T", Ctrl | ImGuiKey_T},
    {Action::Duplicate, Group::Layer, "Duplicate layer", "Ctrl+J", Ctrl | ImGuiKey_J},
    {Action::Delete, Group::Layer, "Delete layer", "Ctrl+Delete", Ctrl | ImGuiKey_Delete},
    {Action::AddMask, Group::Layer, "Add layer mask", nullptr},
    {Action::InvertMask, Group::Layer, "Invert layer mask", nullptr},
    {Action::RemoveMask, Group::Layer, "Remove layer mask", nullptr},
    {Action::Up, Group::Layer, "Move layer up", "Ctrl+]", Ctrl | ImGuiKey_RightBracket},
    {Action::Down, Group::Layer, "Move layer down", "Ctrl+[", Ctrl | ImGuiKey_LeftBracket},
    {Action::MergeDown, Group::Layer, "Merge down", "Ctrl+E", Ctrl | ImGuiKey_E},
    {Action::MergeVisible, Group::Layer, "Merge visible", "Ctrl+Shift+E", Ctrl | Shift | ImGuiKey_E},
    {Action::Fit, Group::View, "Fit canvas", "Ctrl+0", Ctrl | ImGuiKey_0},
    {Action::Actual, Group::View, "Actual pixels", "Ctrl+1", Ctrl | ImGuiKey_1},
    {Action::ZoomIn, Group::View, "Zoom in", "Ctrl+=", Ctrl | ImGuiKey_Equal},
    {Action::ZoomOut, Group::View, "Zoom out", "Ctrl+-", Ctrl | ImGuiKey_Minus},
    {Action::PixelGrid, Group::View, "Pixel grid", "Ctrl+'", Ctrl | ImGuiKey_Apostrophe},
    {Action::Focus, Group::Workspace, "Canvas focus", "F11", ImGuiKey_F11},
    {Action::ResetLayout, Group::Workspace, "Reset workspace layout", nullptr},
    {Action::ReferencePanel, Group::Workspace, "Reference panel", nullptr},
    {Action::BrushStudio, Group::Workspace, "Brush Studio", "Shift+B", Shift | ImGuiKey_B},
    {Action::Palette, Group::Workspace, "Search commands", "Ctrl+K", Ctrl | ImGuiKey_K},
    {Action::Accessibility, Group::Workspace, "Accessibility…", "Ctrl+Shift+F6"}
};

std::span<const Workspace::Command> Workspace::CommandList() { return Commands; }

Workspace::Tab* Workspace::FindTab(std::uint64_t id) {
    for (auto& tab : m_Tabs) if (tab.id == id) return &tab;
    return nullptr;
}

core::Document* Workspace::Active() {
    if (auto* tab = FindTab(m_Current)) return tab->document.get();
    return nullptr;
}

const core::Document* Workspace::Active() const {
    for (const auto& tab : m_Tabs) if (tab.id == m_Current) return tab.document.get();
    return nullptr;
}

void Workspace::Add(std::unique_ptr<core::Document> document) {
    const auto id = m_NextId++;
    m_Tabs.push_back({id, std::move(document), std::make_unique<ViewState>(), {}, 0, ImGui::GetTime() + 20.0});
    Activate(id);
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
    if (m_Tabs.size() >= 8) {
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

bool Workspace::Enabled(Action action) const {
    const auto* doc = Active();
    const auto* layer = doc ? doc->layers.Selected() : nullptr;
    switch (action) {
    case Action::New: return m_Tabs.size() < 8;
    case Action::Recover: return !m_RecoveryDirectory.empty();
    case Action::Open: case Action::Quit: case Action::Focus: case Action::PixelGrid:
    case Action::ResetLayout: case Action::Palette: case Action::Accessibility: case Action::ReferencePanel: case Action::BrushStudio: return true;
    default: break;
    }
    if (!doc) return false;
    const auto& layers = doc->layers;
    const auto* insertionParent = layer && layer->props.kind == core::LayerKind::Group ? layer
        : layer ? layers.Find(layer->props.parent) : nullptr;
    const auto canInsert = [&](core::LayerKind kind) {
        return layers.HasCapacity(kind) && (!insertionParent ||
            (!insertionParent->props.locked && layers.Depth(insertionParent->id) < core::LayerStack::MaxGroupDepth));
    };
    switch (action) {
    case Action::Crop: return !m_Canvas.Cropping();
    case Action::TransformLayer: return layer && layer->image && layer->props.visible && !layer->props.locked;
    case Action::ResetCrop: return layers.CanvasBounds() != layers.SourceBounds();
    case Action::Undo: return doc->history.CanUndo() || m_Canvas.Busy() || m_Property.layer;
    case Action::Redo: return doc->history.CanRedo() && !m_Canvas.Busy() && !m_Property.layer;
    case Action::Deselect: case Action::Feather: case Action::InvertSelection:
    case Action::ExpandSelection: case Action::ContractSelection: return !doc->selection.Empty();
    case Action::ClearPixels: case Action::FillSelection: return !doc->selection.Empty() && core::commands::CanPaint(*doc);
    case Action::RasterLayer: return canInsert(core::LayerKind::Raster);
    case Action::Adjustment: return canInsert(core::LayerKind::BrightnessContrast);
    case Action::Levels: return canInsert(core::LayerKind::Levels);
    case Action::Curves: return canInsert(core::LayerKind::Curves);
    case Action::HueSaturation: return canInsert(core::LayerKind::HueSaturation);
    case Action::BlackWhite: return canInsert(core::LayerKind::BlackWhite);
    case Action::NewGroup: return canInsert(core::LayerKind::Group);
    case Action::GroupLayers: return core::commands::CanGroupSelection(*doc);
    case Action::Ungroup: case Action::RasterizeGroup:
        return layer && layer->props.kind == core::LayerKind::Group;
    case Action::Clip: {
        if (!layer || layer->props.locked || layer->props.clipped) return false;
        auto* base = layers.At(layers.Sibling(layer->id, -1));
        while (base && base->props.clipped) base = layers.At(layers.Sibling(base->id, -1));
        return base && (base->props.kind == core::LayerKind::Raster || base->props.kind == core::LayerKind::Group);
    }
    case Action::Unclip: return layer && layer->props.clipped && !layer->props.locked;
    case Action::MoveOut: return layer && layer->props.parent && !layer->props.locked;
    case Action::Duplicate: return layer && layers.ValidateDuplicate(layer->id) == core::LayerTreeError::None;
    case Action::Delete: return layer && layers.ValidateDelete(layer->id) == core::LayerTreeError::None;
    case Action::AddMask: return layer && !layer->props.locked && !layer->mask && layers.HasMaskCapacity();
    case Action::InvertMask: case Action::RemoveMask: return layer && layer->mask && !layer->props.locked;
    case Action::Up: case Action::Down:
        return AdjacentLayerDrop(layers, action == Action::Up).has_value();
    case Action::MergeDown: return layer && layers.Sibling(layer->id, -1) >= 0;
    case Action::MergeVisible: return layers.Count() > 1;
    default: return true;
    }
}

void Workspace::Execute(Action action) {
    if (!Enabled(action)) return;
    if (action == Action::BrushStudio) {
        m_ShowBrushStudio = !m_ShowBrushStudio;
        m_FocusBrushStudio = m_ShowBrushStudio;
        return;
    }
    if (action == Action::ReferencePanel) {
        m_Docks.reference = !m_Docks.reference;
        m_FocusReference = m_Docks.reference;
        return;
    }
    if (action == Action::Undo && m_Canvas.HasPaintDraft()) { m_Canvas.CancelPaintDraft(); return; }
    m_Canvas.EndGesture();
    if (action != Action::Crop) m_Canvas.CancelCrop();
    FinishProperty();
    auto* doc = Active();
    using namespace core::commands;
    switch (action) {
    case Action::ReferencePanel: case Action::BrushStudio: break;
    case Action::New: m_ShowNew = true; break;
    case Action::Open: AskPath(PathMode::Open); break;
    case Action::Recover: ScanRecovery(); m_ShowRecovery = true; break;
    case Action::PrintSize: m_PrintPpi = doc->layers.ResolutionPpi(); m_ShowPrint = true; break;
    case Action::Save:
        if (doc->Path().empty()) AskPath(PathMode::Save, m_Current);
        else HandlePath(PathMode::Save, m_Current, doc->Path(), true);
        break;
    case Action::SaveAs: AskPath(PathMode::Save, m_Current); break;
    case Action::Export: AskPath(PathMode::Export, m_Current); break;
    case Action::Close: AskClose(m_Current); break;
    case Action::Quit: RequestQuit(); break;
    case Action::Undo: doc->history.Undo(doc->layers); break;
    case Action::Redo: doc->history.Redo(doc->layers); break;
    case Action::Crop: m_Canvas.BeginCrop(); break;
    case Action::TransformLayer: {
        const auto& layer = *doc->layers.Selected();
        m_TransformTab = m_Current;
        m_TransformDraft = {layer.id, layer.props.x, layer.props.y, layer.props.affine};
        m_ShowTransform = true;
        break;
    }
    case Action::ResetCrop: ResetCanvasCrop(*doc); m_Canvas.Fit(); break;
    case Action::SelectAll: SetSelection(*doc, doc->layers.CanvasBounds()); break;
    case Action::Deselect: SetSelection(*doc, {}); break;
    case Action::ColorRange:
        std::copy_n(m_Canvas.Brush().color.begin(), 3, m_RangeColor.begin());
        m_ShowColorRange = true;
        break;
    case Action::InvertSelection: InvertSelection(*doc); break;
    case Action::Feather: case Action::ExpandSelection: case Action::ContractSelection:
        m_ShowSelectionRadius = action;
        break;
    case Action::ClearPixels: ClearSelectionPixels(*doc); break;
    case Action::FillSelection:
        if (!FillSelection(*doc, m_Canvas.Brush().color)) Report("Cannot fill the selected pixels.", true);
        break;
    case Action::RasterLayer: AddLayer(*doc, core::LayerKind::Raster); break;
    case Action::Adjustment: case Action::Levels: case Action::Curves: case Action::HueSaturation: case Action::BlackWhite: {
        const auto kind = action == Action::Levels ? core::LayerKind::Levels
            : action == Action::Curves ? core::LayerKind::Curves
            : action == Action::HueSaturation ? core::LayerKind::HueSaturation
            : action == Action::BlackWhite ? core::LayerKind::BlackWhite : core::LayerKind::BrightnessContrast;
        AddLayer(*doc, kind);
        m_Docks.properties = true;
        if (!m_Focus) ImGui::SetWindowFocus("Properties");
        break;
    }
    case Action::NewGroup: AddLayer(*doc, core::LayerKind::Group); break;
    case Action::GroupLayers: GroupSelection(*doc); break;
    case Action::Ungroup: {
        const auto group = doc->layers.Selected()->id;
        const auto error = core::ValidateUngroup(doc->layers, group);
        if (error == core::GroupOperationError::EffectsConfirmation) BeginUngroup(*doc, group);
        else if (error != core::GroupOperationError::None) Report(core::GroupOperationMessage(error), true);
        else if (!Ungroup(*doc, group)) Report("Could not ungroup the layer.", true);
        break;
    }
    case Action::RasterizeGroup: {
        const auto id = doc->layers.Selected()->id;
        const auto plan = core::PlanGroupRender(doc->layers, core::GroupRenderAction::Rasterize, id);
        if (!plan) Report(core::GroupOperationMessage(plan.error), true);
        else if (!m_Canvas.Composite().RasterizeGroup(*doc, id)) Report("Could not rasterize the group.", true);
        break;
    }
    case Action::Clip: case Action::Unclip:
        SetClipping(*doc, doc->layers.Selected()->id, action == Action::Clip);
        break;
    case Action::MoveOut: {
        const auto* layer = doc->layers.Selected();
        const auto id = layer->id;
        const auto result = MoveLayers(*doc, std::span(&id, 1),
            {layer->props.parent, core::LayerPlacement::Above});
        if (result != core::LayerTreeError::None) Report(core::LayerTreeMessage(result), true);
        break;
    }
    case Action::Duplicate: Duplicate(*doc); break;
    case Action::Delete: DeleteLayer(*doc); break;
    case Action::MergeDown: case Action::MergeVisible: {
        const bool visible = action == Action::MergeVisible;
        const auto plan = core::PlanGroupRender(doc->layers, visible ? core::GroupRenderAction::MergeVisible : core::GroupRenderAction::MergeDown);
        if (!plan) Report(core::GroupOperationMessage(plan.error), true);
        else if (!m_Canvas.Composite().Merge(*doc, visible)) Report("Could not merge the layers.", true);
        break;
    }
    case Action::Up: case Action::Down: {
        const auto drop = AdjacentLayerDrop(doc->layers, action == Action::Up);
        const auto result = MoveLayers(*doc, doc->layers.MultiSelected(), *drop);
        if (result != core::LayerTreeError::None) Report(core::LayerTreeMessage(result), true);
        break;
    }
    case Action::AddMask: AddMask(*doc); break;
    case Action::InvertMask: InvertMask(*doc); break;
    case Action::RemoveMask: RemoveMask(*doc); break;
    case Action::Fit: m_Canvas.Fit(); break;
    case Action::Actual: m_Canvas.Actual(); break;
    case Action::ZoomIn: m_Canvas.ZoomStep(true); break;
    case Action::ZoomOut: m_Canvas.ZoomStep(false); break;
    case Action::PixelGrid: m_Canvas.ShowGrid() = !m_Canvas.ShowGrid(); break;
    case Action::Focus: m_Focus = !m_Focus; m_LastTabDrawn = 0; break;
    case Action::ResetLayout: m_Reset = true; m_Focus = false; m_Docks = {}; break;
    case Action::Accessibility: m_ShowAccessibility = true; break;
    case Action::Palette: m_ShowPalette = true; m_Search.fill(0); m_PaletteIndex = 0; break;
    }
}

void Workspace::Tick() {
    try {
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
        if (m_Activate) Activate(std::exchange(m_Activate, 0));
        if (m_Tool) m_Canvas.UseTool(*std::exchange(m_Tool, {}));
        if (m_Action) Execute(*std::exchange(m_Action, {}));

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

void Workspace::RenderShortcuts() {
    if (m_Transfer || m_ShowNew || m_ShowPath || m_ShowPalette || m_ShowClose || m_ShowAccessibility ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::GetIO().WantTextInput) return;
    for (const auto& command : Commands) {
        if (const auto chord = EffectiveChord(command); chord && Enabled(command.action) && ImGui::IsKeyChordPressed(chord)) {
            Queue(command.action);
            return;
        }
    }
    if (ImGui::IsKeyChordPressed(ImGuiKey_Delete) && !Enabled(Action::Deselect)) Queue(Action::Delete);
    if (ImGui::IsKeyChordPressed(Ctrl | ImGuiKey_Y)) Queue(Action::Redo);
    if (ImGui::IsKeyChordPressed(Ctrl | ImGuiKey_KeypadAdd)) Queue(Action::ZoomIn);
    if (ImGui::IsKeyChordPressed(Ctrl | ImGuiKey_KeypadSubtract)) Queue(Action::ZoomOut);
    if (ImGui::IsKeyChordPressed(Alt | ImGuiKey_LeftBracket) || ImGui::IsKeyChordPressed(Alt | ImGuiKey_RightBracket)) {
        if (auto* doc = Active(); doc && !m_Canvas.Busy() && !m_Property.layer) {
            const int direction = ImGui::IsKeyPressed(ImGuiKey_LeftBracket) ? -1 : 1;
            if (auto* layer = doc->layers.At(doc->layers.SelectedIndex() + direction)) doc->layers.Select(layer->id);
        }
    }
    if (ImGui::IsKeyChordPressed(Ctrl | Shift | ImGuiKey_F6)) { Queue(Action::Accessibility); return; }
    if (ImGui::IsKeyChordPressed(Ctrl | ImGuiKey_F6)) CyclePanelFocus();
    for (auto tool : Tools)
        if (const auto chord = EffectiveToolChord(tool.name, tool.key); chord && ImGui::IsKeyChordPressed(chord))
            m_Tool = tool.tool;
}

void Workspace::RenderMenu(GLFWwindow* window) {
    if (!ImGui::BeginMenuBar()) return;
    if (m_Theme == WorkspaceTheme::Printroom) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("G  GRAPHITE STUDIO");
    } else m_Brand.DrawWordmark();
    ImGui::Dummy({9, 0});
    for (int index = 0; index <= static_cast<int>(Group::Workspace); ++index) {
        if (!ImGui::BeginMenu(GroupName(static_cast<Group>(index)))) continue;
        for (const auto& command : Commands) {
            if (static_cast<int>(command.group) != index) continue;
            const bool toggled = (command.action == Action::Focus && m_Focus) ||
                (command.action == Action::PixelGrid && m_Canvas.ShowGrid()) ||
                (command.action == Action::ReferencePanel && m_Docks.reference) ||
                (command.action == Action::BrushStudio && m_ShowBrushStudio);
            const auto shortcut = ShortcutLabel(command);
            if (AccessibleMenuItem(command.text, shortcut.empty() ? nullptr : shortcut.c_str(), toggled, Enabled(command.action)))
                Queue(command.action);
        }
        if (index == static_cast<int>(Group::Workspace)) {
            ImGui::Separator();
            RenderAppearanceMenu();
            ImGui::Separator();
            ImGui::MenuItem("Layers", nullptr, &m_Docks.layers);
            ImGui::MenuItem("Properties", nullptr, &m_Docks.properties);
            ImGui::MenuItem("History", nullptr, &m_Docks.history);
            ImGui::MenuItem("Color", nullptr, &m_Docks.color);
            ImGui::Separator();
            if (AccessibleMenuItem("Graphics settings…", nullptr, false, true)) {
                m_DraftGraphics = m_PreferredGraphics;
                m_ShowGraphics = true;
            }
            ImGui::MenuItem("Icon library", nullptr, &m_ShowIconLibrary);
            RenderPanelFocusMenu();
            if (ImGui::BeginMenu("Window")) {
                const auto control = [&](Icon icon, const char* label) {
                    const bool activated = ImGui::MenuItem(label);
                    if (ImGui::IsItemVisible()) {
                        const auto first = ImGui::GetItemRectMin(), last = ImGui::GetItemRectMax();
                        m_Brand.DrawIcon(icon, {first.x + 12, (first.y + last.y) * .5f}, 19, ImGui::GetColorU32(ActiveAccent()));
                    }
                    return activated;
                };
                if (control(Icon::WindowMinimize, "     Minimize")) glfwIconifyWindow(window);
                const bool maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED);
                if (maximized) {
                    if (control(Icon::WindowRestore, "     Restore")) glfwRestoreWindow(window);
                } else if (control(Icon::WindowMaximize, "     Maximize")) {
                    glfwMaximizeWindow(window);
                }
                if (control(Icon::WindowClose, "     Close")) RequestQuit();
                ImGui::EndMenu();
            }
        }
        ImGui::EndMenu();
    }
    const auto binding = ActionShortcutLabel(Action::Palette);
    const auto search = std::string("Search commands") + (binding.empty() ? "" : "   " + binding);
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - ImGui::CalcTextSize(search.c_str()).x - 24));
    const bool clickedSearch = ImGui::MenuItem((search + "###CommandSearch").c_str());
    const bool nativeSearch = NativeAccessibleItem("Search commands", AccessibleRole::MenuItem, true);
    if (clickedSearch || nativeSearch) Queue(Action::Palette);
    ImGui::EndMenuBar();
}

void Workspace::CreateDock(ImGuiID id, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(id, size);
    ImGuiID left, right, middle, inspector, layers;
    const auto preset = m_Theme;
    const bool atelier = preset == WorkspaceTheme::Atelier;
    const bool blueprint = preset == WorkspaceTheme::Blueprint;
    const bool printroom = preset == WorkspaceTheme::Printroom;
    const bool signal = preset == WorkspaceTheme::Signal;
    const float scale = m_Accessibility.scalePercent / 100.0f;
    const float toolWidth = signal ? 148.0f * scale : atelier ? 54.0f : 65.0f;
    const float toolbar = std::clamp(toolWidth / size.x, .045f, signal ? .29f : .09f);
    ImGui::DockBuilderSplitNode(id, ImGuiDir_Left, toolbar, &left, &middle);
    const float sidebarWidth = atelier ? 249.0f : blueprint ? 355.0f : printroom ? 420.0f : signal ? 360.0f : 330.0f;
    ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right,
        std::clamp(sidebarWidth / size.x, atelier ? .16f : .20f, printroom ? .50f : .38f), &right, &middle);
    ImGui::DockBuilderSplitNode(right, ImGuiDir_Up,
        atelier ? .48f : blueprint ? .62f : printroom ? .71f : signal ? .28f : .41f, &inspector, &layers);

    if (atelier) {
        m_SelectAtelierLayers = true;
        ImGuiID shelf;
        const float target = std::clamp(120.f * scale / size.y, .13f, .31f);
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, target, &shelf, &middle);
        ImGui::DockBuilderDockWindow(BrushStudioPanel::ShelfWindowTitle, shelf);
    }
    for (auto node : {left, middle})
        if (auto* dock = ImGui::DockBuilderGetNode(node))
            dock->LocalFlags |= ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoDockingOverMe;
    ImGui::DockBuilderDockWindow("Tools", left);
    ImGui::DockBuilderDockWindow("Canvas", middle);
    if (printroom) ImGui::DockBuilderDockWindow(PrintroomProof::WindowTitle, inspector);
    if (atelier) ImGui::DockBuilderDockWindow(gui::ReferencePanel::WindowTitle, inspector);
    ImGui::DockBuilderDockWindow("Color", atelier || printroom || blueprint ? layers : inspector);
    ImGui::DockBuilderDockWindow("History", atelier || printroom || blueprint ? layers : inspector);
    ImGui::DockBuilderDockWindow("Properties", atelier || printroom ? layers : inspector);
    if (!atelier) ImGui::DockBuilderDockWindow(gui::ReferencePanel::WindowTitle, printroom || blueprint ? layers : inspector);
    ImGui::DockBuilderDockWindow("Layers", layers);
    for (const auto& [node, window] : {std::pair{inspector, printroom ? PrintroomProof::WindowTitle
        : atelier ? gui::ReferencePanel::WindowTitle : blueprint ? "Properties" : nullptr},
        std::pair{layers, preset != WorkspaceTheme::SilentOrbit ? "Layers" : nullptr}}) {
        if (window)
            if (auto* dock = ImGui::DockBuilderGetNode(node))
                dock->SelectedTabId = ImHashStr(window);
    }
    ImGui::DockBuilderFinish(id);
}

void Workspace::Render(GLFWwindow* window) {
    m_Canvas.Composite().SourceTextures().Collect();
    m_Tablet.Poll();
    const auto cursor = ImGui::GetIO().MousePos;
    m_Canvas.SetPenPressure(m_Tablet.PressureAt(cursor.x, cursor.y));
    ApplyAccessibility();
    m_Canvas.SetBlueprintGuides(m_Theme == WorkspaceTheme::Blueprint);
    RenderShortcuts();
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##GraphiteWorkspace", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);
    RenderMenu(window);
    const bool welcome = m_Tabs.empty();
    if (!welcome) RenderOptions();
    const auto available = ImGui::GetContentRegionAvail();
    const ImVec2 size{std::max(1.0f, available.x), std::max(1.0f, available.y - 34.0f)};
    const auto id = ImGui::GetID("EditorDock-v1");
    if (m_Reset || !ImGui::DockBuilderGetNode(id)) {
        CreateDock(id, size);
        m_Reset = false;
    }

    if (welcome) {
        ImGui::DockSpace(id, {0, 0}, ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, CanvasSurround());
        if (ImGui::BeginChild("##Welcome", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
            const auto newShortcut = ActionShortcutLabel(Action::New);
            const auto openShortcut = ActionShortcutLabel(Action::Open);
            const auto selection = RenderWelcomeScreen(m_Brand, m_Canvas.Composite().SourceTextures(), m_Recent.Entries(), ImGui::GetContentRegionAvail(),
                newShortcut.c_str(), openShortcut.c_str());
            switch (selection.action) {
            case WelcomeAction::New:
                if (selection.preset) SelectPreset(*selection.preset);
                Queue(Action::New);
                break;
            case WelcomeAction::Open: Queue(Action::Open); break;
            case WelcomeAction::OpenRecent: QueueOpen(selection.path); break;
            case WelcomeAction::None: break;
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    } else if (m_Focus) {
        ImGui::DockSpace(id, {0, 0}, ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, CanvasSurround());
        ImGui::BeginChild("##FocusCanvas", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
        RenderCanvas(ImGui::GetContentRegionAvail());
        ImGui::EndChild();
        ImGui::PopStyleColor();
    } else {
        ImGui::DockSpace(id, size);
    }
    RenderStatus();
    ImGui::End();

    if (!welcome && !m_Focus) {
        RenderToolbar();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, CanvasSurround());
        if (ImGui::Begin("Canvas", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse))
            RenderCanvas(ImGui::GetContentRegionAvail());
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        if (m_Docks.properties) RenderProperties();
        if (m_Docks.layers) {
            if (std::exchange(m_SelectAtelierLayers, false) && m_Theme == WorkspaceTheme::Atelier)
                ImGui::SetNextWindowFocus();
            RenderLayers();
        }
        if (m_Docks.color) RenderColor();
        if (m_Docks.history) RenderHistory();
    }
    if (m_Property.layer && !ImGui::IsAnyItemActive()) FinishProperty();
#ifdef GRAPHITE_LIVE_AGENT
    RenderAgent();
#endif
    RenderDialogs();
    RenderAccessibility();
    if (std::exchange(m_FocusReference, false) && m_Docks.reference) ImGui::SetNextWindowFocus();
    if (m_Docks.reference) m_Reference.Render(m_Docks.reference);
    if (std::exchange(m_FocusBrushStudio, false) && m_ShowBrushStudio) ImGui::SetNextWindowFocus();
    auto& activeBrush = m_Canvas.Brush();
    m_BrushStudio.Render(m_ShowBrushStudio, activeBrush, m_Canvas.SampleVisibleSmudge());
    if (!welcome && !m_Focus && m_Theme == WorkspaceTheme::Atelier)
        m_BrushStudio.RenderShelf(activeBrush, m_Canvas.SampleVisibleSmudge(), m_ShowBrushStudio);
    if (!welcome && !m_Focus && m_Theme == WorkspaceTheme::Printroom)
        m_PrintroomProof.Render(Active(), m_Canvas.Busy() || m_Canvas.Transforming() ||
            m_Canvas.HasPaintDraft() || bool(m_Transfer) || m_Property.layer != 0);
    else m_PrintroomProof.Suspend();
    if (m_BrushStudio.TakeApplied()) {
        const auto tool = m_Canvas.ActiveTool();
        const auto target = activeBrush.smudge ? Tool::Smudge : activeBrush.erase ? Tool::Eraser
            : tool == Tool::BrushPath ? Tool::BrushPath : Tool::Brush;
        if (tool != target) m_Tool = target;
    }
    RenderGraphicsSettings();
    m_Brand.RenderLibrary(m_ShowIconLibrary);
}

void Workspace::RenderCanvas(ImVec2 size) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {11, 7});
    if (ImGui::BeginTabBar("##Documents", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_NoCloseWithMiddleMouseButton)) {
        const bool syncing = m_LastTabDrawn != m_Current;
        for (const auto& tab : m_Tabs) {
            const auto& doc = *tab.document;
            const auto label = doc.Name() + "###document-" + std::to_string(tab.id);
            bool open = true;
            ImGuiTabItemFlags flags = doc.Dirty() ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
            if (tab.id == m_Current && syncing) flags |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(label.c_str(), &open, flags)) {
                if (!open) m_CloseJob = tab.id;
                else if (tab.id != m_Current && !syncing) m_Activate = tab.id;
                ImGui::EndTabItem();
            }
            if (!open) m_CloseJob = tab.id;
        }
        ImGui::EndTabBar();
        m_LastTabDrawn = m_Current;
    }
    ImGui::PopStyleVar();
    m_Canvas.Render(ImGui::GetContentRegionAvail());
}

void Workspace::RenderStatus() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12, 4});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::BeginChild("##Status", {0, 27}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    if (const auto* doc = Active()) {
        ImGui::Text("%.0f%%", m_Canvas.Zoom() * 100);
        ImGui::SameLine(65);
        ImGui::TextDisabled("%d × %d   /   RGBA 8-bit", doc->layers.CanvasBounds().w, doc->layers.CanvasBounds().h);
        const auto point = m_Canvas.Pixel();
        if (point.x >= 0) {
            ImGui::SameLine(270);
            ImGui::TextDisabled("X %d   Y %d", int(point.x) - doc->layers.CanvasBounds().x, int(point.y) - doc->layers.CanvasBounds().y);
        }
        if (doc->layers.EditingMask()) {
            ImGui::SameLine(420);
            ImGui::TextColored(ActiveAccent(), "Mask");
        }
    } else {
        ImGui::TextDisabled("Ready");
    }
    if (!m_Message.empty() && ImGui::GetTime() < m_MessageUntil) {
        const float x = ImGui::GetWindowWidth() - ImGui::CalcTextSize(m_Message.c_str()).x - 16;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), x));
        const auto error = m_Theme == WorkspaceTheme::Printroom ? ImVec4(.49f, .14f, .11f, 1) : theme::Editor::TextError;
        ImGui::TextColored(m_Error ? error : ActiveAccent(), "%s", m_Message.c_str());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void Workspace::AskPath(PathMode mode, std::uint64_t id) {
    m_PathTab = id;
    m_PathInput.fill(0);
    m_PathError.clear();
    m_Overwrite.clear();
    std::string suggested;
    if (auto* tab = FindTab(id)) {
        if (mode == PathMode::Save && !tab->document->Path().empty())
            suggested = core::PathText(tab->document->Path());
        else
            suggested = tab->document->Name() + (mode == PathMode::Save ? ".gsp" : ".png");
    }
#ifdef _WIN32
    const auto nativeMode = mode == PathMode::Open ? platform::DialogMode::Open :
        mode == PathMode::Save ? platform::DialogMode::Project : platform::DialogMode::Export;
    const auto chosen = platform::ChooseFile(nativeMode, suggested);
    if (!chosen.empty()) {
        auto path = core::PathFromText(chosen);
        std::error_code error;
        if (mode != PathMode::Open && std::filesystem::exists(path, error)) {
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
    if (!FindTab(id)) return false;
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
    const auto it = std::find_if(m_Tabs.begin(), m_Tabs.end(), [id](const Tab& tab) { return tab.id == id; });
    if (it == m_Tabs.end()) return;
    if (m_Current == id) {
        const auto next = std::next(it);
        Activate(next != m_Tabs.end() ? next->id : it != m_Tabs.begin() ? std::prev(it)->id : 0);
    }
    RemoveCheckpoint(*it);
    std::erase_if(m_CollapsedGroups, [id](const auto& item) { return item.first == id; });
    m_Tabs.erase(it);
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

} // namespace gui
