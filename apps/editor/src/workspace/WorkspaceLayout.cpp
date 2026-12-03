#include "gui/Workspace.h"
#include "gui/BrandAssets.h"
#include "core/Document.h"
#include "gui/Theme.h"
#include "gui/NativeAccessibility.h"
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
    const float toolbar = std::min(58.0f / size.x, .13f);
    ImGui::DockBuilderSplitNode(id, ImGuiDir_Left, toolbar, &left, &middle);
    ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right,
        std::clamp(326.0f / size.x, .18f, .36f), &right, &middle);
    ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, .34f, &inspector, &layers);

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
    if (auto* dock = ImGui::DockBuilderGetNode(inspector))
        dock->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr("Properties"));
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
    const float scale = ImGui::GetFontSize() / theme::Editor::BodyFontSize;
    const float statusHeight = ImGui::GetFrameHeight() + 6.0f * scale;
    const ImVec2 size{std::max(1.0f, available.x), std::max(1.0f, available.y - statusHeight - ImGui::GetStyle().ItemSpacing.y)};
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
    RenderStatus(statusHeight);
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
    const float scale = ImGui::GetFontSize() / theme::Editor::BodyFontSize;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12 * scale, 6 * scale});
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

void Workspace::RenderStatus(float height) {
    const float scale = ImGui::GetFontSize() / theme::Editor::BodyFontSize;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12 * scale, 3 * scale});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::BeginChild("##Status", {0, height}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    const auto* doc = Active();
    const auto* focus = m_Focus ? "Docks" : "Focus";
    const auto& style = ImGui::GetStyle();
    const auto width = [&](const char* label) { return ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x; };
    const float right = ImGui::GetWindowContentRegionMax().x -
        (doc ? width("Fit") + width("100%") + width(focus) + 2 * style.ItemSpacing.x : 0);
    const auto text = ImGui::GetCursorScreenPos();
    const float limit = ImGui::GetWindowPos().x + right - style.ItemSpacing.x;
    ImGui::PushClipRect(text, {limit, text.y + ImGui::GetFrameHeight()}, true);

    ImGui::AlignTextToFramePadding();
    if (doc) {
        const auto bounds = doc->layers.CanvasBounds();
        ImGui::Text("%.0f%%", m_Canvas.Zoom() * 100.0f);
        ImGui::SameLine(0, 12 * scale);
        ImGui::TextDisabled("%d × %d px", bounds.w, bounds.h);
        if (doc->layers.EditingMask()) {
            ImGui::SameLine(0, 12 * scale);
            ImGui::TextUnformatted("Mask");
        }
        if (m_Canvas.Mirrored() || m_Canvas.Rotation() != 0.0f) {
            ImGui::SameLine(0, 12 * scale);
            ImGui::TextDisabled("%.0f°%s", m_Canvas.Rotation(), m_Canvas.Mirrored() ? " / Mirrored" : "");
        }
        const auto point = m_Canvas.Pixel();
        if (point.x >= 0 && limit - ImGui::GetItemRectMax().x > 155.0f * scale) {
            ImGui::SameLine(0, 12 * scale);
            ImGui::TextDisabled("X %d  Y %d", int(point.x) - bounds.x, int(point.y) - bounds.y);
        }
    } else {
        ImGui::TextDisabled("Ready");
    }
    if (!m_Message.empty() && ImGui::GetTime() < m_MessageUntil) {
        ImGui::SameLine(0, 16 * scale);
        ImGui::TextColored(m_Error ? theme::Editor::TextError : ActiveMuted(), "%s", m_Message.c_str());
        ImGui::SetItemTooltip("%s", m_Message.c_str());
    }
    ImGui::PopClipRect();
    if (doc) {
        ImGui::SameLine(right, 0);
        if (AccessibleButton("Fit")) Queue(Action::Fit);
        ImGui::SetItemTooltip("Fit canvas to available space");
        ImGui::SameLine();
        if (AccessibleButton("100%")) Queue(Action::Actual);
        ImGui::SetItemTooltip("View actual pixels");
        ImGui::SameLine();
        if (AccessibleButton(focus)) Queue(Action::Focus);
        ImGui::SetItemTooltip(m_Focus ? "Show workspace panels" : "Focus on canvas");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace gui
