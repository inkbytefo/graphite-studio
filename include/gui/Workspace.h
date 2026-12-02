#pragma once

#include "gui/CanvasView.h"
#include <array>
#include <optional>
#include <span>
#include <utility>

namespace gui {

class Workspace {
public:
    bool Init() { return m_Canvas.Init(); }
    void Tick();
    void Render();
    void QueueOpen(const std::filesystem::path& path);
    void RequestQuit();
    bool WantsQuit() const { return m_Quit; }

private:
    enum class Action {
        New, Open, Save, SaveAs, Export, Close, Quit,
        Undo, Redo, SelectAll, Deselect, ClearPixels,
        RasterLayer, Adjustment, Levels, Duplicate, Delete, MergeDown, MergeVisible, Up, Down,
        AddMask, InvertMask, RemoveMask,
        Fit, Actual, ZoomIn, ZoomOut, PixelGrid, Focus, ResetLayout, Palette
    };
    enum class Group { File, Edit, Select, Layer, View, Workspace };
    enum class PathMode { Open, Save, Export };
    struct Command {
        Action action;
        Group group;
        const char* text;
        const char* shortcut;
        ImGuiKeyChord chord = 0;
    };
    struct Tab {
        std::uint64_t id;
        std::unique_ptr<core::Document> document;
        std::unique_ptr<ViewState> view;
    };
    struct Docks {
        bool layers = true, properties = true, history = true, color = true;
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
    void RenderShortcuts();
    void RenderMenu();
    void RenderOptions();
    void RenderCanvas(ImVec2 size);
    void RenderToolbar();
    void RenderLayers();
    void RenderProperties();
    void RenderHistory();
    void RenderColor();
    void RenderStatus();
    void RenderDialogs();
    void RenderNew();
    void RenderPath();
    void RenderPalette();
    void RenderClose();
    void CreateDock(ImGuiID id, ImVec2 size);
    void AskPath(PathMode mode, std::uint64_t tab = 0);
    bool HandlePath(PathMode mode, std::uint64_t tab, const std::filesystem::path& path);
    bool Open(const std::filesystem::path& path);
    void AskClose(std::uint64_t id);
    void Close(std::uint64_t id);
    void ContinueQuit();
    void FinishProperty(bool cancel = false);
    void TrackProperty(core::Layer& layer, const core::LayerProperties& before,
                       const char* label, const core::LayerProperties& proposed, bool changed);
    void Report(std::string text, bool error = false);

    CanvasView m_Canvas;
    std::vector<Tab> m_Tabs;
    std::uint64_t m_Current = 0, m_NextId = 1, m_Activate = 0, m_LastTabDrawn = 0;
    std::uint64_t m_ClosePrompt = 0, m_SaveThenClose = 0;
    bool m_Focus = false, m_Reset = false, m_Quit = false, m_QuitRequested = false;
    Docks m_Docks;
    PropertyEdit m_Property;
    std::optional<Action> m_Action;
    std::optional<Tool> m_Tool;
    std::optional<int> m_HistoryJump;
    std::optional<std::pair<std::uint64_t, int>> m_Reorder;
    std::vector<std::filesystem::path> m_Open;
    std::optional<std::pair<PathMode, std::filesystem::path>> m_PathJob;
    std::optional<PathMode> m_PathMode;
    std::uint64_t m_PathTab = 0;
    bool m_ShowPath = false, m_ShowNew = false, m_ShowPalette = false, m_ShowClose = false;
    std::array<char, 4096> m_PathInput{};
    std::array<char, 128> m_Search{};
    std::array<char, 1025> m_LayerName{};
    std::uint64_t m_RenameLayer = 0;
    std::uint64_t m_RenameTab = 0;
    std::array<char, 256> m_NewName{"Untitled"};
    int m_Width = 1920, m_Height = 1080, m_Background = 1, m_Preset = 1, m_PaletteIndex = 0;
    bool m_Create = false;
    std::string m_Message;
    std::string m_PathError;
    std::filesystem::path m_Overwrite;
    std::optional<std::uint64_t> m_CloseJob;
    bool m_Discard = false, m_SaveClose = false;
    bool m_Error = false;
    double m_MessageUntil = 0;
};

} // namespace gui
