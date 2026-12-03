#pragma once

#include "gui/BrushStudioCatalog.h"
#include "gui/BrushStudioPreview.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace gui {

class BrushStudioPanel {
public:
    static constexpr const char* WindowTitle = "Brush Studio";
    static constexpr const char* ShelfWindowTitle = "Brush shelf";
    void SetDirectory(std::filesystem::path directory);
    void Render(bool& open, core::BrushParams& active, bool& smudgeVisible);
    void RenderShelf(bool& open, core::BrushParams& active, bool& smudgeVisible, bool& openStudio);
    bool TakeApplied();

private:
    enum class Dialog { None, Duplicate, Import, Export, Tip, Grain };
    bool StorePreset(core::BrushDefinition definition);
    void Pick(const core::BrushDefinition& definition);
    void Apply(core::BrushParams& active, bool& smudgeVisible);
    void OpenDialog(Dialog action);
    void RenderDialog();
    void RenderLibrary(core::BrushParams& active, bool& smudgeVisible);
    void RenderRecipe(core::BrushParams& active, bool& smudgeVisible);

    BrushStudioCatalog m_Catalog;
    BrushStudioPreview m_Preview;
    std::optional<core::BrushDefinition> m_Draft;
    std::string m_FilterFamily;
    std::array<char, 128> m_Search{};
    std::array<char, 4096> m_DialogInput{};
    std::string m_Status, m_Error, m_DialogError;
    Dialog m_Dialog = Dialog::None;
    bool m_OpenDialog = false, m_FavoritesOnly = false, m_Applied = false;

};

} // namespace gui
