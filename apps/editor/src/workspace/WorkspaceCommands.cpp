#include "gui/Workspace.h"
#include "core/DocumentCommands.h"
#include "core/VectorSvg.h"
#include "core/GroupOperations.h"
#include "core/RasterPaint.h"
#include "gui/BrandAssets.h"
#include "gui/NativeAccessibility.h"
#include "gui/Theme.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>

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
    {Action::ImportSvg, Group::File, "Import SVG as vector layer", nullptr},
    {Action::ExportSvg, Group::File, "Export active vector layer as SVG", nullptr},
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
    {Action::VectorLayer, Group::Layer, "New vector layer", nullptr},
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
    {Action::MirrorView, Group::View, "Mirror canvas view", "F4", ImGuiKey_F4},
    {Action::RotateViewLeft, Group::View, "Rotate canvas view left", "Alt+,", Alt | ImGuiKey_Comma},
    {Action::RotateViewRight, Group::View, "Rotate canvas view right", "Alt+.", Alt | ImGuiKey_Period},
    {Action::ResetViewOrientation, Group::View, "Reset canvas orientation", nullptr},
    {Action::Guides, Group::View, "Rulers and guides", nullptr},
    {Action::Proof, Group::View, "Print proof", nullptr},
    {Action::BrushShelf, Group::Workspace, "Brush Shelf", nullptr},
    {Action::Navigator, Group::View, "Navigator", nullptr},
    {Action::Focus, Group::Workspace, "Canvas focus", "F11", ImGuiKey_F11},
    {Action::ResetLayout, Group::Workspace, "Reset workspace layout", nullptr},
    {Action::ReferencePanel, Group::Workspace, "Reference panel", nullptr},
    {Action::BrushStudio, Group::Workspace, "Brush Studio", "Shift+B", Shift | ImGuiKey_B},
    {Action::Palette, Group::Workspace, "Search commands", "Ctrl+K", Ctrl | ImGuiKey_K},
    {Action::Accessibility, Group::Workspace, "Accessibility…", "Ctrl+Shift+F6"}
};

std::span<const Workspace::Command> Workspace::CommandList() { return Commands; }

bool Workspace::Enabled(Action action) const {
    const auto* doc = Active();
    const auto* layer = doc ? doc->layers.Selected() : nullptr;
    switch (action) {
    case Action::New: return m_Tabs.HasRoom();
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
    case Action::MirrorView: case Action::RotateViewLeft: case Action::RotateViewRight:
        return m_Canvas.CanNavigate();
    case Action::ResetViewOrientation:
        return m_Canvas.CanNavigate() && (m_Canvas.Mirrored() || m_Canvas.Rotation() != 0);
    case Action::Guides: return true;
    case Action::BrushShelf: case Action::Proof: case Action::Navigator: return !m_Focus;
    case Action::Crop: return !m_Canvas.Cropping();
    case Action::TransformLayer: return layer && layer->image && layer->props.visible && !layer->props.locked;
    case Action::ResetCrop: return layers.CanvasBounds() != layers.SourceBounds();
    case Action::Undo: return doc->history.CanUndo() || m_Canvas.Busy() || m_Property.layer;
    case Action::Redo: return doc->history.CanRedo() && !m_Canvas.Busy() && !m_Property.layer;
    case Action::Deselect: case Action::Feather: case Action::InvertSelection:
    case Action::ExpandSelection: case Action::ContractSelection: return !doc->selection.Empty();
    case Action::ClearPixels: case Action::FillSelection: return !doc->selection.Empty() && core::commands::CanPaint(*doc);
    case Action::ExportSvg: return core::CanExportSelectedVectors(layers);
    case Action::ImportSvg: case Action::VectorLayer: return canInsert(core::LayerKind::Vector);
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
    switch (action) {
    case Action::MirrorView: m_Canvas.ToggleMirror(); return;
    case Action::RotateViewLeft: m_Canvas.SetRotation(m_Canvas.Rotation() - 15); return;
    case Action::RotateViewRight: m_Canvas.SetRotation(m_Canvas.Rotation() + 15); return;
    case Action::ResetViewOrientation: m_Canvas.ResetOrientation(); return;
    case Action::Guides: m_ShowGuides = !m_ShowGuides; return;
    case Action::BrushShelf:
        m_ShowBrushShelf = !m_ShowBrushShelf;
        m_FocusBrushShelf = m_ShowBrushShelf;
        return;
    case Action::Proof:
        m_ShowProof = !m_ShowProof;
        m_FocusProof = m_ShowProof;
        return;
    case Action::Navigator:
        m_Docks.navigator = !m_Docks.navigator;
        m_FocusNavigator = m_Docks.navigator;
        return;
    default: break;
    }
    if (action == Action::Undo && m_Canvas.HasPaintDraft()) { m_Canvas.CancelPaintDraft(); return; }
    m_Canvas.EndGesture();
    if (action != Action::Crop) m_Canvas.CancelCrop();
    FinishProperty();
    auto* doc = Active();
    using namespace core::commands;
    switch (action) {
    case Action::ReferencePanel: case Action::BrushStudio: case Action::Navigator:
    case Action::Guides: case Action::BrushShelf: case Action::Proof:
    case Action::MirrorView: case Action::RotateViewLeft: case Action::RotateViewRight:
    case Action::ResetViewOrientation: break;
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
    case Action::ImportSvg: AskPath(PathMode::ImportSvg, m_Current); break;
    case Action::ExportSvg: AskPath(PathMode::Svg, m_Current); break;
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
    case Action::VectorLayer:
        if (AddLayer(*doc, core::LayerKind::Vector)) m_Tool = Tool::Vector;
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
    case Action::ResetLayout: m_Reset = true; m_Focus = false; m_Docks = {}; m_ShowBrushShelf = m_ShowProof = m_ShowGuides = false; break;
    case Action::Accessibility: m_ShowAccessibility = true; break;
    case Action::Palette: m_ShowPalette = true; m_Search.fill(0); m_PaletteIndex = 0; break;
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
    if (m_Canvas.ActiveTool() != Tool::Vector && ImGui::IsKeyChordPressed(ImGuiKey_Delete) && !Enabled(Action::Deselect)) Queue(Action::Delete);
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
    const float scale = ImGui::GetFontSize() / theme::Editor::BodyFontSize;
    if (ImGui::GetWindowWidth() >= 940.0f * scale) {
        m_Brand.DrawWordmark();
    } else {
        const float mark = ImGui::GetFontSize() + 2 * ImGui::GetStyle().FramePadding.y;
        const auto pos = ImGui::GetCursorScreenPos();
        m_Brand.DrawMark(*ImGui::GetWindowDrawList(), {pos.x + 4 * scale, pos.y + 3 * scale},
            {pos.x + mark - 2 * scale, pos.y + mark - 3 * scale});
        ImGui::Dummy({mark, 0});
    }
    ImGui::Dummy({6 * scale, 0});
    for (int index = 0; index <= static_cast<int>(Group::Workspace); ++index) {
        if (!ImGui::BeginMenu(GroupName(static_cast<Group>(index)))) continue;
        for (const auto& command : Commands) {
            if (static_cast<int>(command.group) != index) continue;
            const bool toggled = (command.action == Action::Focus && m_Focus) ||
                (command.action == Action::PixelGrid && m_Canvas.ShowGrid()) ||
                (command.action == Action::MirrorView && m_Canvas.Mirrored()) ||
                (command.action == Action::Guides && m_ShowGuides) ||
                (command.action == Action::BrushShelf && m_ShowBrushShelf) ||
                (command.action == Action::Proof && m_ShowProof) ||
                (command.action == Action::Navigator && m_Docks.navigator) ||
                (command.action == Action::ReferencePanel && m_Docks.reference) ||
                (command.action == Action::BrushStudio && m_ShowBrushStudio);
            const auto shortcut = ShortcutLabel(command);
            if (AccessibleMenuItem(command.text, shortcut.empty() ? nullptr : shortcut.c_str(), toggled, Enabled(command.action)))
                Queue(command.action);
        }
        if (index == static_cast<int>(Group::View) && Active()) {
            ImGui::Separator();
            ImGui::BeginDisabled(!m_Canvas.CanNavigate());
            float angle = m_Canvas.Rotation();
            ImGui::SetNextItemWidth(110.0f * ImGui::GetFontSize() / 15.0f);
            if (ImGui::SliderFloat("Canvas angle", &angle, -180.0f, 180.0f, "%.1f deg"))
                m_Canvas.SetRotation(angle);
            NativeAccessibleItem("Canvas viewing angle", AccessibleRole::Slider);
            ImGui::EndDisabled();
        }
        if (index == static_cast<int>(Group::Workspace)) {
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
    const auto wide = std::string("Search commands") + (binding.empty() ? "" : "   " + binding);
    const float padding = 22.0f * scale;
    const char* compact = ImGui::GetContentRegionAvail().x >= ImGui::CalcTextSize("Search").x + padding ? "Search" : "";
    const auto search = ImGui::GetContentRegionAvail().x >= ImGui::CalcTextSize(wide.c_str()).x + padding ? wide : compact;
    if (search.empty()) {
        ImGui::EndMenuBar();
        return;
    }
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - ImGui::CalcTextSize(search.c_str()).x - padding));
    const bool clickedSearch = ImGui::MenuItem((search + "###CommandSearch").c_str());
    const bool nativeSearch = NativeAccessibleItem("Search commands", AccessibleRole::MenuItem, true);
    if (clickedSearch || nativeSearch) Queue(Action::Palette);
    ImGui::EndMenuBar();
}

} // namespace gui
