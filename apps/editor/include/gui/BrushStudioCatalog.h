#pragma once

#include "core/BrushLibrary.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace gui {

// Owns the editor's bounded local library and its saved favourite IDs. Preset
// files use the same document-core codec as the agent.
class BrushStudioCatalog {
public:
    bool SetDirectory(std::filesystem::path directory);
    std::vector<std::string_view> Families() const;
    std::vector<const core::BrushDefinition*> Matching(std::string_view search = {},
        std::string_view family = {}, bool favoritesOnly = false) const;
    bool IsFavorite(const std::string& id) const { return m_Favorites.contains(id); }
    const core::BrushDefinition* Find(std::string_view id) const;
    bool StoreFavorite(const std::string& id, bool value, std::string& error);
    const core::BrushDefinition* StorePreset(core::BrushDefinition definition, std::string& error);

private:
    void Load();
    std::string NewId(std::string_view name) const;

    std::filesystem::path m_Directory;
    std::vector<core::BrushDefinition> m_Presets;
    std::unordered_set<std::string> m_Favorites;
};

} // namespace gui
