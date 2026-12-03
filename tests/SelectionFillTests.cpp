#include "core/RasterPaint.h"
#include "core/DocumentCommands.h"

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace core;
using namespace core::commands;

namespace {
using Color = std::array<unsigned char, 4>;
void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
Color Pixel(const Document& doc, int x, int y) {
    const auto& pixels = doc.layers.Selected()->image->Pixels();
    const auto i = (std::size_t(y) * doc.layers.Width() + x) * 4;
    return {pixels[i], pixels[i+1], pixels[i+2], pixels[i+3]};
}

void SelectedFillAndHistory() {
    auto doc = Document::Create("Fill fixture", 8, 6, {0, 0, 255, 255});
    Check(bool(doc), "fixture");
    Check(!FillSelection(*doc, {1, 0, 0, 1}), "fill requires an explicit selection");
    Check(SetSelection(*doc, {2, 1, 3, 2}), "rectangle");
    const int before = doc->history.CurrentIndex();
    Check(FillSelection(*doc, {1, 0, 0, 1}), "paint selected raster");
    Check(doc->history.CurrentIndex() == before + 1, "exactly one undo state");
    Check(doc->selection == Rect{2, 1, 3, 2}, "selection retained");
    for (int y = 0; y < 6; ++y) for (int x = 0; x < 8; ++x) {
        const bool inside = x >= 2 && x < 5 && y >= 1 && y < 3;
        Check(Pixel(*doc, x, y) == (inside ? Color{255, 0, 0, 255} : Color{0, 0, 255, 255}), "exact interior + untouched exterior");
    }
    Check(FillSelection(*doc, {1, 0, 0, 1}), "repeating a valid fill is a no-op");
    Check(doc->history.CurrentIndex() == before + 1, "no-op does not consume history");
    Check(doc->history.Undo(doc->layers) && Pixel(*doc, 2, 1) == Color{0, 0, 255, 255}, "undo");
    Check(doc->history.Redo(doc->layers) && Pixel(*doc, 2, 1) == Color{255, 0, 0, 255}, "redo");
}

void FractionalCoverageAndMask() {
    auto doc = Document::Create("Coverage", 5, 4, {0, 0, 255, 128});
    Check(SetSelection(*doc, {1, 0, 3, 1}), "select coverage row");
    auto coverage = std::make_shared<Bytes>(20, 0);
    (*coverage)[2] = 128; (*coverage)[3] = 255;
    doc->selectionPixels = coverage;
    Check(FillSelection(*doc, {1, 0, 0, .5f}), "fractional source-over fill");
    Check(Pixel(*doc, 1, 0) == Color{0, 0, 255, 128}, "zero-coverage pixel untouched");
    Check(Pixel(*doc, 2, 0) == Color{102, 0, 152, 159}, "quarter-effective-opacity straight source-over");
    Check(Pixel(*doc, 3, 0) == Color{169, 0, 85, 191}, "half-opacity straight source-over");
    Check(doc->selectionPixels == coverage, "fractional selection retained");

    Check(SetSelection(*doc, {}), "clear before opaque mask creation");
    Check(AddMask(*doc), "opaque mask");
    Check(doc->layers.EditingMask(), "mask target selected");
    Check(SetSelection(*doc, {1, 1, 2, 1}), "mask selection");
    Check(FillSelection(*doc, {0, 0, 0, .5f}), "half-opacity black mask fill");
    const auto& mask = doc->layers.Selected()->mask->Pixels();
    Check(mask[5] == 255 && mask[6] == 127 && mask[7] == 127 && mask[8] == 255, "mask alpha interpolation");
    Check(Pixel(*doc, 1, 1) == Color{0, 0, 255, 128}, "unchanged RGBA while painting mask");
}

void FailedShaderIsAtomic() {
    auto doc = Document::Create("Atomic painter", 4, 3, {0, 0, 255, 255});
    const auto before = doc->layers.Selected()->image->Pixels();
    const auto history = doc->history.CurrentIndex();
    try {
        PaintRaster(*doc, "Invalid shade", [](float x, float) {
            return std::array<float, 4>{x > 1 ? 1.5f : 1.0f, 0, 0, 1};
        });
        throw std::runtime_error("invalid sampled color must fail");
    } catch (const std::invalid_argument&) {
        Check(doc->layers.Selected()->image->Pixels() == before, "partial raster write rolled back");
        Check(doc->history.CurrentIndex() == history, "failed paint has no undo entry");
    }
}

void CropAndAffineCoordinates() {
    auto doc = Document::Create("Transformed", 7, 6, {0, 0, 0, 255});
    const auto id = doc->layers.Selected()->id;
    Check(SetLayerTransform(*doc, id, 1, 0, {2, 1, 0, 0, 0}), "scale and translate");
    Check(SetCanvasCrop(*doc, {3, 2, 3, 2}), "cropped visible canvas");
    Check(PaintRaster(*doc, "Test paint", [](float x, float y) {
        return std::array<float, 4>{x / 8, y / 8, 0, 1};
    }), "paint visible transformed target");
    Check(Pixel(*doc, 0, 2) == Color{0, 0, 0, 255}, "outside crop remains unmodified");
    Check(Pixel(*doc, 1, 2) == Color{127, 79, 0, 255}, "canvas sample at transformed pixel center (4,2.5)");
    Check(Pixel(*doc, 2, 2) == Color{0, 0, 0, 255}, "crop excludes far edge");
    Check(Pixel(*doc, 1, 1) == Color{0, 0, 0, 255}, "crop excludes upper row");
    Check(!FillSelection(*doc, {1, 0, 0, 1}), "unselected fill rejected even with crop");
    Check(SetSelection(*doc, {3, 2, 3, 2}), "select cropped area");
    Check(!FillSelection(*doc, {std::numeric_limits<float>::quiet_NaN(), 0, 0, 1}), "invalid color rejected");
    auto props = doc->layers.Selected()->props;
    props.locked = true;
    Check(UpdateLayer(*doc, id, props), "lock test target");
    Check(!FillSelection(*doc, {1, 0, 0, 1}), "locked layer rejected");
}
}

int main() {
    try {
        SelectedFillAndHistory();
        FractionalCoverageAndMask();
        FailedShaderIsAtomic();
        CropAndAffineCoordinates();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
