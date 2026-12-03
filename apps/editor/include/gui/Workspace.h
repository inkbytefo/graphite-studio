#pragma once
#include <set>

#include "core/RecoveryWrite.h"
#include "gui/CanvasView.h"
#include "gui/TabletInput.h"
#include "gui/Accessibility.h"
#include "gfx/Preferences.h"
#include "gui/DocumentPresets.h"
#include "gui/RecentProjects.h"
#include "gui/ReferencePanel.h"
#include "gui/NavigatorPanel.h"
#include "gui/BrushStudioPanel.h"
#include "gui/WorkspaceThemes.h"
#include "gui/WorkspaceTabs.h"
#include "gui/PrintroomProof.h"
#ifdef GRAPHITE_LIVE_AGENT
#include "agent/LiveSession.h"
#endif
#include <array>
#include <atomic>
#include <future>
#include <optional>
#include <span>
#include <utility>
#include <vector>

struct GLFWwindow;

namespace gui {

class BrandAssets;

class Workspace {
public:
    explicit Workspace(const BrandAssets& brand) : m_Brand(brand) {}
    bool Init(GLFWwindow* window) { m_Tablet.Init(window); return m_Canvas.Init(); }
    void LoadRecentProjects(std::filesystem::path file) { m_Recent.Load(std::move(file)); }
    void LoadThemes(const std::filesystem::path& configDirectory);
    void PrepareThemeFrame();
    void SaveThemeLayout();
    void BeginPointerFrame() { m_Tablet.BeginFrame(); }
    void SetGraphicsPreferences(std::filesystem::path path, gfx::Backend preferred, bool recovered, bool overridden);
    void LoadAccessibility(std::filesystem::path file);
    void SetBrushDirectory(std::filesystem::path directory) { m_BrushStudio.SetDirectory(std::move(directory)); }
    void Tick();
    void Render(GLFWwindow* window);
    void QueueOpen(const std::filesystem::path& path);
    void RequestQuit();
    void EnableRecovery(const std::filesystem::path& directory);
#ifdef GRAPHITE_LIVE_AGENT
    void EnableAgent(const std::filesystem::path& path) { m_Live = std::make_unique<agent::LiveSession>(path); }
#endif
    bool WantsQuit() const { return m_Quit; }

private:
    enum class Action {
        New, Open, Recover, PrintSize, Save, SaveAs, Export, Close, Quit,
        Undo, Redo, Crop, ResetCrop, SelectAll, Deselect, ColorRange, Feather, InvertSelection, ExpandSelection, ContractSelection, ClearPixels, FillSelection,
        RasterLayer, Adjustment, Levels, Curves, HueSaturation, BlackWhite, TransformLayer, Duplicate, Delete, MergeDown, MergeVisible, Up, Down,
        AddMask, InvertMask, RemoveMask, NewGroup, GroupLayers, Ungroup, RasterizeGroup, Clip, Unclip, MoveOut,
        Fit, Actual, ZoomIn, ZoomOut, PixelGrid, MirrorView, RotateViewLeft, RotateViewRight, ResetViewOrientation, Navigator,
        Focus, ResetLayout, Palette, Accessibility, ReferencePanel, BrushStudio
    };
    enum class Group { File, Edit, Select, Layer, View, Workspace };
    enum class PathMode { Open, Save, Export };
    using TransferPhase = core::TransferPhase;
    using TransferState = core::BackgroundTransfer;
    struct PathJob {
        PathMode mode;
        std::uint64_t tab;
        std::filesystem::path path;
        bool replace = false;
    };
    struct TransferJob {
        PathMode mode = PathMode::Save;
        std::uint64_t tab = 0, revision = 0;
        std::filesystem::path path;
        std::shared_ptr<TransferState> state;
        std::future<std::string> future;
        int ppi = 0;
        bool replace = false, waitingForGpu = false;
    };

    struct Command {
        Action action;
        Group group;
        const char* text;
        const char* shortcut;
        ImGuiKeyChord chord = 0;
    };
    using Tab = WorkspaceTabs::Tab;
    struct Docks {
        bool layers = true, properties = true, history = true, color = true, reference = false, navigator = false;
    };
    struct PropertyEdit {
        std::uint64_t layer = 0;
        core::LayerProperties before;
        const char* label = nullptr;
    };
    static const Command Commands[];
    static std::span<const Command> CommandList();
    static const char* GroupName(Group group);

    core::Document* Active();
    const core::Document* Active() const;
    Tab* FindTab(std::uint64_t id);
    void Add(std::unique_ptr<core::Document> document);
    void Activate(std::uint64_t id);
    void Queue(Action action) { m_Action = action; }
    bool Enabled(Action action) const;
    void Execute(Action action);
    void ProcessCloseRequests();
    void ProcessPendingEdits();
    void ProcessOpenRequests();
    void RenderShortcuts();
    void RenderAccessibility();
    void RenderGraphicsSettings();
    void RenderPanelFocusMenu();
    void CyclePanelFocus();
    void ApplyAccessibility();
    bool SaveAccessibility(const AccessibilitySettings& settings);
    std::vector<AccessibilityBinding> AccessibilityBindings() const;
    ImGuiKeyChord EffectiveChord(const Command& command) const;
    std::string ShortcutLabel(const Command& command) const;
    std::string ActionShortcutLabel(Action action) const;
    ImGuiKeyChord EffectiveToolChord(std::string_view name, ImGuiKeyChord fallback) const;
    std::string ToolShortcutLabel(std::string_view name, ImGuiKeyChord fallback) const;
    void RenderMenu(GLFWwindow* window);
    void RenderOptions();
    void RenderCanvas();
    void RenderToolbar();
    void RenderLayers();
    void RenderProperties();
    void RenderCurve(core::Layer& layer);
    void RenderHistogram(const core::Document& document);
    void RenderHistory();
    void RenderColor();
    void RenderStatus();
    void RenderDialogs();
    bool StartFileTransfer(PathMode mode, std::uint64_t tab, const std::filesystem::path& path, bool replace);
    void TickFileTransfer();
    void FinishFileTransfer(std::string error);
    void RenderFileTransfer();
    void RenderNativeOverwrite();
    void RenderNew();
    void SelectPreset(int preset);
    void RenderPath();
    void RenderPalette();
    void RenderClose();
    void RenderRecovery();
    void RenderPrintSize();
    void RenderTransform();
    void RenderUngroup();
    void BeginUngroup(const core::Document& doc, std::uint64_t group);
    void RenderSelectionDialogs();
    void TickRecovery();
    void RemoveCheckpoint(Tab& tab);
    void ScanRecovery();
    void CreateDock(ImGuiID id, ImVec2 size);
    void RenderAppearanceMenu();
    void ActivateTheme(WorkspaceTheme theme);
    void LoadThemeLayout();
    Docks DefaultDocks(WorkspaceTheme theme) const;
    void AskPath(PathMode mode, std::uint64_t tab = 0);
    bool HandlePath(PathMode mode, std::uint64_t tab, const std::filesystem::path& path, bool replace = false);
    bool Open(const std::filesystem::path& path);
    void AskClose(std::uint64_t id);
    void Close(std::uint64_t id);
    void ContinueQuit();
    void FinishProperty(bool cancel = false);
    void TrackProperty(core::Layer& layer, const core::LayerProperties& before,
                       const char* label, const core::LayerProperties& proposed, bool changed);
    void Report(std::string text, bool error = false);

    TabletInput m_Tablet;
    CanvasView m_Canvas;
    std::filesystem::path m_GraphicsFile;
    gfx::Backend m_PreferredGraphics = gfx::Backend::Auto;
    gfx::Backend m_DraftGraphics = gfx::Backend::Auto;
    bool m_GraphicsRecovered = false, m_GraphicsOverridden = false, m_ShowGraphics = false;
    std::string m_GraphicsError;
    AccessibilitySettings m_Accessibility, m_AccessibilityDraft;
    std::optional<ImGuiStyle> m_UnscaledStyle;
    std::filesystem::path m_AccessibilityFile;
    std::array<char, 96> m_AccessibilityChordText{};
    std::string m_AccessibilityError, m_AccessibilitySelected;
    bool m_ShowAccessibility = false;
    int m_AppliedAccessibilityScale = 0;
    std::size_t m_PanelFocusIndex = 0;
    std::optional<std::size_t> m_PendingPanelFocus;
    struct RecoveryWork {
        std::unique_ptr<core::RecoveryWrite> writer;
        std::filesystem::path checkpoint;
        std::uint64_t tab, revision;
    };
    std::optional<RecoveryWork> m_RecoveryWrite;
    struct RecoveryFile {
        std::filesystem::path path;
        std::filesystem::file_time_type date;
    };
    std::filesystem::path m_RecoveryDirectory;
    std::filesystem::path m_RecoveryJob;
    std::vector<RecoveryFile> m_RecoveryFiles;
    std::string m_RecoveryPrefix;
    bool m_ShowRecovery = false;
#ifdef GRAPHITE_LIVE_AGENT
    void TickAgent();
    void RenderAgent();
    std::unique_ptr<agent::LiveSession> m_Live;
    bool m_HadAgentReview = false;
#endif
    WorkspaceTabs m_Tabs;
    std::uint64_t m_Current = 0, m_Activate = 0, m_LastTabDrawn = 0;
    std::uint64_t m_ClosePrompt = 0, m_SaveThenClose = 0;
    const BrandAssets& m_Brand;
    RecentProjects m_Recent;
    gui::ReferencePanel m_Reference;
    bool m_FocusReference = false;
    NavigatorPanel m_Navigator;
    bool m_FocusNavigator = false;
    std::array<float, 4> m_BackgroundInk{1, 1, 1, 1};
    BrushStudioPanel m_BrushStudio;
    bool m_ShowBrushStudio = false, m_FocusBrushStudio = false;
    bool m_ShowIconLibrary = false;
    bool m_Focus = false, m_Reset = false, m_Quit = false, m_QuitRequested = false;
    Docks m_Docks;
    WorkspaceTheme m_Theme = WorkspaceTheme::SilentOrbit;
    std::optional<WorkspaceTheme> m_RequestedTheme;
    bool m_SelectAtelierLayers = false;
    std::filesystem::path m_ThemeDirectory;
    std::string m_ThemeLayoutPath;
    std::array<std::optional<Docks>, WorkspaceThemes.size()> m_ThemeDocks;
    std::array<std::string, WorkspaceThemes.size()> m_ThemeLayouts;
    PrintroomProof m_PrintroomProof;
    PropertyEdit m_Property;
    int m_CurvePoint = -1, m_CurveChannel = 0, m_HistogramChannel = 0;
    std::uint64_t m_HistogramTab = 0, m_HistogramRevision = 0;
    std::array<std::array<float, 256>, 4> m_Histogram{};
    std::optional<Action> m_Action;
    std::optional<Tool> m_Tool;
    std::optional<int> m_HistoryJump;
    struct LayerDropJob {
        std::uint64_t tab;
        std::vector<std::uint64_t> ids;
        core::LayerDrop target;
    };
    std::optional<LayerDropJob> m_LayerDrop;
    std::set<std::pair<std::uint64_t, std::uint64_t>> m_CollapsedGroups;
    std::vector<std::filesystem::path> m_Open;
    std::optional<PathJob> m_PathJob, m_NativeOverwrite;
    std::optional<PathMode> m_PathMode;
    std::uint64_t m_PathTab = 0;
    std::optional<TransferJob> m_Transfer;
    bool m_ShowTransfer = false, m_ShowNativeOverwrite = false;
    bool m_ShowPath = false, m_ShowNew = false, m_ShowPalette = false, m_ShowClose = false;
    std::array<char, 4096> m_PathInput{};
    std::array<char, 128> m_Search{};
    std::array<char, 1025> m_LayerName{};
    std::uint64_t m_RenameLayer = 0;
    std::uint64_t m_RenameTab = 0;
    std::array<char, 256> m_NewName{"Untitled"};
    int m_PrintPpi = core::LayerStack::DefaultPpi;
    int m_Width = DocumentPresets[DefaultPreset].width, m_Height = DocumentPresets[DefaultPreset].height;
    int m_Ppi = DocumentPresets[DefaultPreset].ppi, m_Background = 1, m_Preset = DefaultPreset, m_PaletteIndex = 0;
    bool m_Create = false, m_ShowPrint = false;
    bool m_ShowColorRange = false;
    std::optional<Action> m_ShowSelectionRadius;
    Action m_SelectionRadiusAction = Action::Feather;
    int m_ColorTolerance = 20, m_SelectionRadius = 4;
    std::array<float, 3> m_RangeColor{};
    std::optional<std::pair<Action, std::uint64_t>> m_SelectionJob;
    std::optional<std::pair<std::uint64_t, int>> m_PrintJob;
    struct UngroupPreview {
        std::uint64_t tab = 0, group = 0, revision = 0;
        gfx::Texture before, after;
        int width = 0, height = 0;
    };
    struct UngroupJob {
        std::uint64_t tab, group, revision;
        bool rasterize;
    };
    std::optional<UngroupPreview> m_UngroupPreview;
    std::optional<UngroupJob> m_UngroupJob;
    bool m_ShowUngroup = false;
    render2d::LayerTransformPreview m_TransformDraft;
    std::optional<std::pair<std::uint64_t, render2d::LayerTransformPreview>> m_TransformJob;
    std::uint64_t m_TransformTab = 0;
    bool m_ShowTransform = false, m_LockTransformRatio = false;
    std::string m_Message;
    std::string m_PathError;
    std::filesystem::path m_Overwrite;
    std::optional<std::uint64_t> m_CloseJob;
    bool m_Discard = false, m_SaveClose = false;
    bool m_Error = false;
    double m_MessageUntil = 0;
};

} // namespace gui
