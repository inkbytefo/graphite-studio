#include "core/Document.h"
#include "core/DocumentCommands.h"
#include "core/StagedFile.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
const auto InitialColor = std::array<unsigned char, 4>{19, 47, 83, 255};
const core::Rect Crop{1, 2, 4, 3};

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void CheckData(const core::Document& doc) {
    Check(doc.layers.SourceBounds() == core::Rect{0, 0, 8, 6} && doc.layers.CanvasBounds() == Crop,
        "Recovered dimensions or crop metadata changed.");
    const auto& px = doc.layers.At(0)->image->Pixels();
    Check(px.size() == 8 * 6 * 4, "Source pixel area was lost.");
    for (std::size_t i = 0; i < px.size(); ++i)
        Check(px[i] == InitialColor[i % InitialColor.size()], "Source pixels changed.");
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        Check(argc == 3, "Usage: graphite_project_integrity mode path.");
        const auto mode = core::PathText(std::filesystem::path(argv[1]));
        const std::filesystem::path path = argv[2];
        std::string error;
        if (mode == "save") {
            auto doc = core::Document::Create("Project integrity", 8, 6, InitialColor, 300);
            Check(bool(doc) && core::commands::SetCanvasCrop(*doc, Crop), "Could not create the fixture.");
            Check(doc->Save(path, error), "Could not publish the fixture.");
        } else if (mode == "interrupt") {
            // Die after a partial write but before publication; no destructors run.
            core::StagedFile staged(path);
            std::ofstream out(staged.Temporary(), std::ios::binary);
            out.write("GRAPHITE", 8);
            out.close();
            Check(bool(out), "Could not write temporary bytes.");
            std::_Exit(86);
        } else if (mode == "recover") {
            auto doc = core::Document::Recover(path, error);
            Check(bool(doc) && doc->Dirty() && doc->Path().empty(), "Recovery did not open an unsaved copy.");
            CheckData(*doc);
        } else if (mode == "reject") {
            Check(!core::Document::Open(path, error) && !error.empty(), "Corrupt project was not rejected.");
            error.clear();
            Check(!core::Document::Recover(path, error) && !error.empty(), "Corrupt recovery was not rejected.");
        } else {
            Check(false, "Unknown integrity probe mode.");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
