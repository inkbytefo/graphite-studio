#include "core/Document.h"
#include "core/DocumentCommands.h"
#include "core/Vector.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace core;
void require(bool condition, const char* why) {
    if (!condition) throw std::runtime_error(why);
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "usage: vector-test test.gsp");
        const std::filesystem::path path = argv[1];
        std::filesystem::remove(path);
        auto doc = Document::Create("Eclipse seal", 128, 96, {13,24,31,255});
        require(commands::AddLayer(*doc, LayerKind::Vector, "Editable paths"), "Add vector layer");
        auto* layer = doc->layers.Selected();
        require(layer && !layer->image && layer->props.vectors, "Vector layer is not a raster");
        const auto id = layer->id;
        VectorShape seal = VectorEllipse({12, 12}, {105, 83});
        seal.contours.push_back(VectorEllipse({39, 27}, {82, 66}).contours[0]);
        seal.stroke = {240, 208, 151, 255};
        seal.strokeWidth = 2;
        require(commands::SetVectors(*doc, id, {seal}), "Add compound path");
        auto moved = seal;
        moved.contours[0].nodes[0].point.x += 4;
        require(commands::SetVectors(*doc, id, {moved}), "Node edit");
        require(doc->history.Undo(doc->layers), "Undo node edit");
        require(*doc->layers.Find(id)->props.vectors == VectorArtwork{seal}, "Undo restores cubic exactness");
        require(doc->history.Redo(doc->layers), "Redo node edit");
        require(*doc->layers.Find(id)->props.vectors == VectorArtwork{moved}, "Redo restores new cubic");
        auto invalid = moved;
        invalid.contours[0].nodes[0].in.x = std::numeric_limits<float>::quiet_NaN();
        require(!commands::SetVectors(*doc, id, {invalid}), "Reject non-finite input");
        std::string error;
        require(doc->Save(path, error), error.c_str());
        const auto reopened = Document::Open(path, error);
        require(reopened && reopened->layers.Count() == 2, "Reopen mixed document");
        require(*reopened->layers.Selected()->props.vectors == VectorArtwork{moved}, "Exact persisted vectors");
        std::filesystem::remove(path);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
