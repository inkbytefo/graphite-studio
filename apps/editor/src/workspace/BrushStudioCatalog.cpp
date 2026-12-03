#include "gui/BrushStudioCatalog.h"

#include "core/Document.h"
#include "core/StagedFile.h"

#include <algorithm>
#include <array>
#include <exception>
#include <fstream>
#include <set>
#include <utility>

namespace gui {
namespace {
constexpr std::size_t MaxUserPresets = 96;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& ch : result)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return result;
}

bool IsId(std::string_view text) {
    if (text.empty() || text.size() > 64 || text.front() == '-' || text.back() == '-' ||
        text.find("--") != std::string_view::npos) return false;
    return std::ranges::all_of(text, [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    });
}
} // namespace

bool BrushStudioCatalog::SetDirectory(std::filesystem::path directory) {
    if (directory == m_Directory) return false;
    m_Directory = std::move(directory);
    Load();
    return true;
}

void BrushStudioCatalog::Load() {
    m_Favorites.clear();
    m_Presets.clear();
    if (m_Directory.empty()) return;
    std::error_code error;
    std::filesystem::directory_iterator it(m_Directory, std::filesystem::directory_options::skip_permission_denied, error);
    std::set<std::string> ids;
    constexpr std::size_t MaxDirectoryEntries = 512;
    std::size_t examined = 0;
    const std::filesystem::directory_iterator end;
    for (; !error && it != end && m_Presets.size() < MaxUserPresets && examined++ < MaxDirectoryEntries;
         it.increment(error)) {
        std::error_code typeError;
        if (it->is_symlink(typeError) || !it->is_regular_file(typeError) ||
            Fold(core::PathText(it->path().extension())) != ".gbrush") continue;
        std::string detail;
        auto preset = core::LoadBrush(it->path(), detail);
        if (preset && !core::FindBuiltinBrush(preset->id) && ids.insert(preset->id).second)
            m_Presets.push_back(std::move(*preset));
    }
    std::ranges::sort(m_Presets, {}, &core::BrushDefinition::name);
    std::ifstream file(m_Directory / "favorites-v1.txt", std::ios::binary);
    // A fixed line buffer also rejects an oversized or malformed preferences file.
    std::array<char, 72> line{};
    for (std::size_t i = 0; i < MaxDirectoryEntries && file.getline(line.data(), line.size()); ++i) {
        std::string id(line.data());
        if (!id.empty() && id.back() == '\r') id.pop_back();
        if (IsId(id) && Find(id)) m_Favorites.insert(std::move(id));
    }
}

bool BrushStudioCatalog::StoreFavorite(const std::string& id, bool value, std::string& error) {
    auto next = m_Favorites;
    if (value) next.insert(id);
    else next.erase(id);
    if (!m_Directory.empty()) {
        try {
            std::filesystem::create_directories(m_Directory);
            const core::StagedFile file(m_Directory / "favorites-v1.txt");
            std::ofstream out(file.Temporary(), std::ios::binary);
            const std::set<std::string> ordered(next.begin(), next.end());
            for (const auto& favorite : ordered) out << favorite << '\n';
            out.close();
            if (!out) {
                error = "Could not write brush favourites.";
                return false;
            }
            file.Publish(true);
        } catch (const std::exception&) {
            error = "Could not save brush favourites.";
            return false;
        }
    }
    m_Favorites = std::move(next);
    error.clear();
    return true;
}

std::vector<std::string_view> BrushStudioCatalog::Families() const {
    std::set<std::string_view> families;
    for (const auto& brush : core::BuiltinBrushes()) families.insert(brush.family);
    for (const auto& brush : m_Presets) families.insert(brush.family);
    return {families.begin(), families.end()};
}

std::vector<const core::BrushDefinition*> BrushStudioCatalog::Matching(std::string_view search, std::string_view family,
    bool favoritesOnly) const {
    const auto query = Fold(search);
    std::vector<const core::BrushDefinition*> result;
    const auto append = [&](const auto& brushes) {
        for (const auto& brush : brushes) {
            if (!family.empty() && brush.family != family) continue;
            if (favoritesOnly && !IsFavorite(brush.id)) continue;
            if (query.empty() || Fold(brush.name).find(query) != std::string::npos ||
                Fold(brush.family).find(query) != std::string::npos)
                result.push_back(&brush);
        }
    };
    append(core::BuiltinBrushes());
    append(m_Presets);
    return result;
}

const core::BrushDefinition* BrushStudioCatalog::Find(std::string_view id) const {
    if (const auto* builtin = core::FindBuiltinBrush(id)) return builtin;
    auto found = std::ranges::find_if(m_Presets, [id](const auto& brush) { return brush.id == id; });
    return found == m_Presets.end() ? nullptr : &*found;
}

std::string BrushStudioCatalog::NewId(std::string_view name) const {
    std::string slug = "user-";
    bool separator = false;
    for (char ch : Fold(name)) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            if (separator && slug.size() > 5) slug += '-';
            slug += ch;
            separator = false;
        } else {
            separator = true;
        }
        if (slug.size() >= 49) break;
    }
    if (slug.size() == 5) slug += "brush";
    auto id = slug;
    for (unsigned int i = 2; i <= 1024; ++i) {
        std::error_code error;
        const bool exists = !m_Directory.empty() &&
            std::filesystem::exists(m_Directory / (id + ".gbrush"), error);
        if (!error && !exists && !Find(id)) return id;
        id = slug + "-" + std::to_string(i);
    }
    return {};
}

const core::BrushDefinition* BrushStudioCatalog::StorePreset(core::BrushDefinition definition, std::string& error) {
    if (m_Presets.size() >= MaxUserPresets) {
        error = "The local Brush Studio library is full.";
        return nullptr;
    }
    if (definition.name.empty()) {
        error = "Enter a name for the preset.";
        return nullptr;
    }
    if (m_Directory.empty()) {
        error = "The brush library directory is not available.";
        return nullptr;
    }
    definition.id = NewId(definition.name);
    if (definition.id.empty()) {
        error = "Could not assign a file name in the brush library.";
        return nullptr;
    }
    definition.params.smudgeSource.reset();
    try {
        std::filesystem::create_directories(m_Directory);
        if (!core::SaveBrush(m_Directory / (definition.id + ".gbrush"), definition, error)) return nullptr;
    } catch (const std::exception&) {
        error = "Could not save the preset to the brush library.";
        return nullptr;
    }
    const auto insertedId = definition.id;
    m_Presets.push_back(std::move(definition));
    std::ranges::sort(m_Presets, {}, &core::BrushDefinition::name);
    return Find(insertedId);
}

} // namespace gui
