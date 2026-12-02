#include "core/BrushEngine.h"
#include "core/Document.h"
#include "core/DocumentCommands.h"
#include <filesystem>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const auto path = core::PathFromText(argv[1]);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    auto doc = core::Document::Create("offline", 8, 8, {20, 30, 40, 255});
    std::string error;
    if (!doc) return 2;
    const auto before = doc->layers.At(0)->image->Pixels();
    core::BrushParams ink;
    ink.size = 4.0f;
    core::BrushEngine brush;
    if (!brush.Begin(*doc, ink, 3.5f, 3.5f)) return 4;
    brush.End();
    const auto painted = doc->layers.At(0)->image->Pixels();
    if (painted == before || !doc->history.Undo(doc->layers) ||
        doc->layers.At(0)->image->Pixels() != before ||
        !doc->history.Redo(doc->layers) || doc->layers.At(0)->image->Pixels() != painted) return 5;
    core::Raster raster(128, 64, 1);
    const auto lifetime = raster.Lifetime();
    const auto snapshot = raster.Capture();
    raster.Pixels()[5] = 255;
    raster.Changed({5, 0, 1, 1});
    if (lifetime.expired() || raster.Revision() != 1 || raster.ChangesSince(0) != core::Rect{5, 0, 1, 1}) return 6;
    raster.Restore(snapshot);
    if (raster.Pixels()[5] != 0 || raster.ChangesSince(1) != core::Rect{0, 0, 64, 64}) return 7;
    for (int i = 0; i < 32; ++i) raster.Changed({8, 9, 1, 1});
    if (raster.ChangesSince(0) != core::Rect{0, 0, 128, 64} ||
        raster.ChangesSince(raster.Revision() - 1) != core::Rect{8, 9, 1, 1}) return 8;
    if (!doc->Save(path, error)) {
        std::cerr << error << '\n';
        return 2;
    }
    auto loaded = core::Document::Open(path, error);
    std::filesystem::remove(path, ec);
    if (!loaded || loaded->Name() != "offline" || loaded->layers.Count() != 1 || loaded->Dirty() ||
        loaded->layers.At(0)->image->Pixels() != painted) {
        std::cerr << error << '\n';
        return 3;
    }
}
