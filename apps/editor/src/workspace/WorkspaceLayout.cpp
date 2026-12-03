#include "gui/Workspace.h"
#include "gui/BrandAssets.h"
#include "core/Document.h"
#include "gui/Theme.h"
#include "gui/WelcomeScreen.h"
#include "imgui_internal.h"
#include <algorithm>

namespace gui {

void Workspace::LoadLayout(const std::filesystem::path& configDirectory) {
    if (configDirectory.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(configDirectory, error);
    if (error) return;
    m_LayoutPath = core::PathText(configDirectory / "workspace-v3.ini");
    ImGui::GetIO().IniFilename = m_LayoutPath.c_str();
    ImGui::LoadIniSettingsFromDisk(m_LayoutPath.c_str());
}

void Workspace::SaveLayout() {
    if (!m_LayoutPath.empty()) ImGui::SaveIniSettingsToDisk(m_LayoutPath.c_str());
}

void Workspace::CreateDock(ImGuiID id, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(id, size);
    ImGuiID left, right, middle, inspector, layers;
    const float toolbar = std::clamp(65.0f / size.x, .045f, .09f);
    ImGui::DockBuilderSplitNode(id, ImGuiDir_Left, toolbar, &left, &middle);
    ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right,
        std::clamp(330.0f / size.x, .20f, .38f), &right, &middle);
    ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, .41f, &inspector, &layers);

    for (auto node : {left, middle})
        if (auto* dock = ImGui::DockBuilderGetNode(node))
            dock->LocalFlags |= ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoDockingOverMe;
    ImGui::DockBuilderDockWindow("Tools", left);
    ImGui::DockBuilderDockWindow("Canvas", middle);
    for (const auto* window : {"Properties", "Color", "History", NavigatorPanel::WindowTitle,
            ReferencePanel::WindowTitle, BrushStudioPanel::ShelfWindowTitle, PrintroomProof::WindowTitle})
        ImGui::DockBuilderDockWindow(window, inspector);
    ImGui::DockBuilderDockWindow("Layers", layers);
    ImGui::DockBuilderFinish(id);
}

void Workspace::Render(GLFWwindow* window) {
    m_Canvas.Composite().SourceTextures().Collect();
    m_Tablet.Poll();
    const auto cursor = ImGui::GetIO().MousePos;
    m_Canvas.SetPenPressure(m_Tablet.PressureAt(cursor.x, cursor.y));
    ApplyAccessibility();
    m_Canvas.SetBlueprintGuides(m_ShowGuides);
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
    const auto id = ImGui::GetID("EditorDock-v3");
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
        RenderCanvas();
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
            RenderCanvas();
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        if (m_Docks.navigator) {
            if (std::exchange(m_FocusNavigator, false)) ImGui::SetNextWindowFocus();
            m_Navigator.Render(m_Docks.navigator, m_Canvas);
        }
        if (m_Docks.properties) RenderProperties();
        if (m_Docks.layers) RenderLayers();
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
    if (!welcome && !m_Focus && m_ShowBrushShelf) {
        if (std::exchange(m_FocusBrushShelf, false)) ImGui::SetNextWindowFocus();
        m_BrushStudio.RenderShelf(m_ShowBrushShelf, activeBrush, m_Canvas.SampleVisibleSmudge(), m_ShowBrushStudio);
    }
    if (!welcome && !m_Focus && m_ShowProof) {
        if (std::exchange(m_FocusProof, false)) ImGui::SetNextWindowFocus();
        m_PrintroomProof.Render(m_ShowProof, Active(), m_Canvas.Busy() || m_Canvas.Transforming() ||
            m_Canvas.HasPaintDraft() || bool(m_Transfer) || m_Property.layer != 0);
    } else m_PrintroomProof.Suspend();
    if (m_BrushStudio.TakeApplied()) {
        const auto tool = m_Canvas.ActiveTool();
        const auto target = activeBrush.smudge ? Tool::Smudge : activeBrush.erase ? Tool::Eraser
            : tool == Tool::BrushPath ? Tool::BrushPath : Tool::Brush;
        if (tool != target) m_Tool = target;
    }
    RenderGraphicsSettings();
    m_Brand.RenderLibrary(m_ShowIconLibrary);
}

void Workspace::RenderCanvas() {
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
        if (m_Canvas.Mirrored() || m_Canvas.Rotation() != 0.0f) {
            ImGui::SameLine(doc->layers.EditingMask() ? 474 : 420);
            ImGui::TextColored(ActiveAccent(), "View %.0f deg%s", m_Canvas.Rotation(), m_Canvas.Mirrored() ? " / Mirrored" : "");
        }
    } else {
        ImGui::TextDisabled("Ready");
    }
    if (!m_Message.empty() && ImGui::GetTime() < m_MessageUntil) {
        const float x = ImGui::GetWindowWidth() - ImGui::CalcTextSize(m_Message.c_str()).x - 16;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), x));
        ImGui::TextColored(m_Error ? theme::Editor::TextError : ActiveAccent(), "%s", m_Message.c_str());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace gui
