#include "gui/BrushStudioCatalog.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <system_error>

namespace {

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class TempDirectory {
public:
    explicit TempDirectory(const std::filesystem::path& parent) {
        const auto tag = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 16; ++attempt) {
            const auto path = parent / ("brush-catalog-" + std::to_string(tag) + "-" + std::to_string(attempt));
            if (std::filesystem::create_directory(path)) {
                m_Path = path;
                return;
            }
        }
        throw std::runtime_error("Could not allocate a test directory");
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(m_Path, error);
    }
    const std::filesystem::path& Path() const { return m_Path; }

private:
    std::filesystem::path m_Path;
};

} // namespace

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "pass a writable temporary directory");
        const TempDirectory dir(argv[1]);
        gui::BrushStudioCatalog catalog;
        Check(catalog.SetDirectory(dir.Path()), "set the local library");
        Check(!catalog.SetDirectory(dir.Path()), "report an unchanged directory");
        Check(catalog.Matching({}, {}, true).empty(), "no favourites initially");

        const auto* builtin = catalog.Find("fine-liner");
        Check(builtin != nullptr, "factory preset available");
        Check(!catalog.Matching("FINE LINER").empty(), "case-folded display-name search");
        Check(!catalog.Families().empty(), "family entries");

        std::string error;
        auto recipe = *builtin;
        recipe.name = "Catalog TEST";
        const auto* saved = catalog.StorePreset(recipe, error);
        Check(saved && saved->id == "user-catalog-test", "normalized local ID");
        saved = catalog.StorePreset(recipe, error);
        Check(saved && saved->id == "user-catalog-test-2", "collision-safe local ID");
        Check(catalog.StoreFavorite(builtin->id, true, error), "factory favourite saved");
        Check(catalog.StoreFavorite(saved->id, true, error), "local favourite saved");

        gui::BrushStudioCatalog reopened;
        reopened.SetDirectory(dir.Path());
        Check(reopened.Matching("TEST", recipe.family).size() == 2, "reopened local records in matching family");
        Check(reopened.Matching("TEST", "Nonexistent").empty(), "other families excluded");
        const auto favorites = reopened.Matching({}, {}, true);
        Check(favorites.size() == 2 && favorites[0]->id == builtin->id && favorites[1]->id == saved->id,
            "saved favourite order and IDs match both the panel and shelf");
        Check(reopened.StoreFavorite(builtin->id, false, error), "remove factory favourite");
        gui::BrushStudioCatalog afterRemoval;
        afterRemoval.SetDirectory(dir.Path());
        Check(!afterRemoval.IsFavorite(builtin->id) && afterRemoval.IsFavorite(saved->id), "reopened favourite removal");
        std::cout << "Brush catalog: lookup, ID collisions, filters, persistence and favourites passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
