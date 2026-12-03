#pragma once

#include "core/BrushLibrary.h"
#include "gfx/Texture.h"

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gui {

class BrushStudioPanel {
public:
    static constexpr const char* WindowTitle = "Brush Studio";
    static constexpr const char* ShelfWindowTitle = "Brush shelf";
    void SetDirectory(std::filesystem::path directory);
    void Render(bool& open, core::BrushParams& active, bool& smudgeVisible);
    void RenderShelf(core::BrushParams& active, bool& smudgeVisible, bool& openStudio);
    bool TakeApplied();

private:
    static constexpr int ThumbnailWidth = 176, ThumbnailHeight = 45;
    enum class Dialog { None, Duplicate, Import, Export, Tip, Grain };
    void LoadLocalLibrary();
    bool StoreFavorite(const std::string& id, bool value);
    bool StorePreset(core::BrushDefinition definition);
    std::string NewId(std::string_view name) const;
    const core::BrushDefinition* Find(std::string_view id) const;
    void Pick(const core::BrushDefinition& definition);
    void Apply(core::BrushParams& active, bool& smudgeVisible);
    void OpenDialog(Dialog action);
    void RenderDialog();
    void RenderLibrary(core::BrushParams& active, bool& smudgeVisible);
    void RenderRecipe(core::BrushParams& active, bool& smudgeVisible);
    void RenderPad();
    void ResetPad();
    gfx::TextureView Thumbnail(const core::BrushDefinition& definition);

    std::filesystem::path m_Directory;
    std::vector<core::BrushDefinition> m_Presets;
    std::unordered_set<std::string> m_Favorites;
    std::unordered_map<std::string, gfx::Texture> m_Thumbnails;
    std::optional<core::BrushDefinition> m_Draft;
    std::string m_FilterFamily;
    std::array<char, 128> m_Search{};
    std::array<char, 4096> m_DialogInput{};
    std::string m_Status, m_Error, m_DialogError;
    Dialog m_Dialog = Dialog::None;
    bool m_OpenDialog = false, m_FavoritesOnly = false, m_Applied = false;

    std::unique_ptr<core::Document> m_Pad;
    core::BrushEngine m_PadEngine;
    gfx::Texture m_PadTexture;
    std::optional<std::uint64_t> m_PadTextureRevision;
    float m_PadPressure = 1.0f;
};

} // namespace gui
