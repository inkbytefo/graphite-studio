#include "core/BrushEngine.h"
#include "core/DocumentCommands.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace core;
using namespace core::commands;

namespace {
using Color = std::array<unsigned char, 4>;
constexpr Color Red{255, 0, 0, 255}, Blue{0, 0, 255, 255}, HiddenGreen{0, 255, 0, 0};

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

auto Fixture() {
    auto doc = Document::Create("Smudge", 6, 5, Blue);
    Check(bool(doc), "create fixture");
    return doc;
}

void Seed(Document& doc, int x, int y, Color rgba) {
    auto& raster = *doc.layers.Selected()->image;
    const auto i = (std::size_t(y) * raster.Width() + x) * 4;
    std::copy(rgba.begin(), rgba.end(), raster.Pixels().begin() + i);
    raster.Changed({x, y, 1, 1});
}
Color Pixel(const Document& doc, int x, int y) {
    const auto& raster = *doc.layers.Selected()->image;
    const auto i = (std::size_t(y) * raster.Width() + x) * 4;
    const auto& bytes = raster.Pixels();
    return {bytes[i], bytes[i+1], bytes[i+2], bytes[i+3]};
}

BrushParams Smudge(float size = 1) {
    BrushParams params;
    params.size = size;
    params.hardness = 1;
    params.spacing = 1;
    params.color = {0, 1, 0, 1}; // Must never appear through smudging.
    params.smudge = true;
    params.smudgeStrength = 1;
    params.pressureSize = false;
    params.pressureOpacity = true;
    return params;
}

void TransferAndUndo() {
    auto doc = Fixture();
    Seed(*doc, 1, 2, Red);
    Commit(*doc, "Seed");
    const auto baseline = doc->layers.Selected()->image->Pixels();
    const auto before = doc->history.CurrentIndex();
    BrushEngine brush;
    Check(brush.Begin(*doc, Smudge(3), 1.5f, 2.5f), "stationary pickup");
    brush.Continue(1.5f, 2.5f, .5f);
    brush.End();
    Check(doc->layers.Selected()->image->Pixels() == baseline, "click/pressure only cannot paint");
    Check(doc->history.CurrentIndex() == before, "no undo for pickup");
    Check(brush.Begin(*doc, Smudge(), 1.5f, 2.5f), "start red pickup");
    brush.Continue(2.5f, 2.5f);
    brush.End();
    Check(Pixel(*doc, 1, 2) == Red && Pixel(*doc, 2, 2) == Red, "opaque smear moves existing pigment");
    Check(Pixel(*doc, 2, 1) == Blue && Pixel(*doc, 3, 2) == Blue, "smear remains local");
    Check(doc->history.CurrentIndex() == before + 1, "single history entry");
    Check(doc->history.Entries().back().name == "Smudge stroke", "clear history label");
    Check(doc->history.Undo(doc->layers) && doc->layers.Selected()->image->Pixels() == baseline, "undo smudge");
    Check(doc->history.Redo(doc->layers) && Pixel(*doc, 2, 2) == Red, "redo smudge");
}

void SelectionAndMask() {
    auto doc = Fixture();
    Check(AddMask(*doc), "add mask");
    auto& mask = *doc->layers.Selected()->mask;
    mask.Pixels()[2 * 6 + 1] = 0;
    mask.Changed({1, 2, 1, 1});
    Commit(*doc, "Seed mask");
    Check(SetSelection(*doc, {1, 2, 2, 1}), "restrict selection");
    BrushEngine brush;
    Check(brush.Begin(*doc, Smudge(), 1.5f, 2.5f), "start mask");
    brush.Continue(3.5f, 2.5f);
    brush.End();
    Check(doc->selection == Rect{1, 2, 2, 1}, "smudge preserves active selection");
    Check(mask.Pixels()[2 * 6 + 2] == 0 && mask.Pixels()[2 * 6 + 3] == 255, "mask scalar propagates only inside selection");
    Check(Pixel(*doc, 2, 2) == Blue, "mask smudge leaves image untouched");
}

void TransparentAndCanceled() {
    auto doc = Fixture();
    Seed(*doc, 1, 2, HiddenGreen);
    Seed(*doc, 3, 2, HiddenGreen);
    Commit(*doc, "Seed transparency");
    const auto baseline = doc->layers.Selected()->image->Pixels();
    const auto before = doc->history.CurrentIndex();
    BrushEngine brush;
    Check(brush.Begin(*doc, Smudge(), 1.5f, 2.5f), "pick up transparent source");
    brush.Continue(2.5f, 2.5f);
    brush.End();
    Check(doc->layers.Selected()->image->Pixels() == baseline, "alpha-zero source never paints its hidden RGB or erases");
    Check(brush.Begin(*doc, Smudge(), 2.5f, 2.5f), "pick up blue source");
    brush.Continue(3.5f, 2.5f, .5f);
    Check(Pixel(*doc, 3, 2) == Color{0, 0, 255, 128}, "blue is dragged over transparency without hidden green");
    brush.End(true);
    Check(doc->layers.Selected()->image->Pixels() == baseline, "cancel restores original RGBA exactly");
    Check(doc->history.CurrentIndex() == before, "cancel does not commit");
}

void MirroredFootprint() {
    auto left = Fixture(), right = Fixture();
    for (int y = 0; y < 5; ++y) {
        Seed(*left, 1, y, Red);
        Seed(*right, 4, y, Red);
    }
    auto params = Smudge(3);
    params.spacing = .60f;
    params.hardness = .5f;
    BrushEngine brush;
    Check(brush.Begin(*left, params, 1.5f, 2.5f), "begin left");
    brush.Continue(4.5f, 2.5f);
    brush.End();
    Check(brush.Begin(*right, params, 4.5f, 2.5f), "begin right");
    brush.Continue(1.5f, 2.5f);
    brush.End();
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 6; ++x)
            Check(Pixel(*left, x, y) == Pixel(*right, 5 - x, y), "pickup is independent of pixel traversal direction");
}

void AffineCropAndPartialCoverage() {
    auto doc = Fixture();
    Seed(*doc, 1, 2, Red);
    const auto id = doc->layers.Selected()->id;
    Check(SetLayerTransform(*doc, id, 1, 0, {}), "translate raster to canvas");
    Check(SetCanvasCrop(*doc, {2, 2, 3, 1}), "crop the visible destination");
    Check(SetSelection(*doc, {2, 2, 4, 1}), "selection overlaps crop");
    auto alpha = std::make_shared<Bytes>(30, 0);
    for (int x = 2; x <= 5; ++x) (*alpha)[2 * 6 + x] = x == 4 ? 128 : 255;
    doc->selectionPixels = alpha;
    BrushEngine brush;
    Check(brush.Begin(*doc, Smudge(), 2.5f, 2.5f), "sample transformed source");
    brush.Continue(5.5f, 2.5f);
    brush.End();
    Check(Pixel(*doc, 2, 2) == Red, "canvas-space dab writes corresponding translated raster pixel");
    Check(Pixel(*doc, 3, 2) == Color{96, 0, 159, 255}, "feather limits the degree of smudge");
    Check(Pixel(*doc, 4, 2) == Blue, "crop prevents write even where selection coverage is full");
    Check(doc->selectionPixels == alpha, "coverage buffer retained");
}

void MergedSourceRetouch() {
    auto doc = Fixture();
    Seed(*doc, 2, 2, Red);
    const auto baseId = doc->layers.Selected()->id;
    Check(AddLayer(*doc, LayerKind::Raster, "Retouch"), "add empty retouch layer");
    const auto retouchId = doc->layers.Selected()->id;
    Check(SetLayerTransform(*doc, retouchId, 1, 0, {}), "translate empty target relative to source");
    Check(SetCanvasCrop(*doc, {2, 2, 4, 1}), "crop the composite source");
    Check(SetSelection(*doc, {2, 2, 3, 1}), "restrict smear within source bounds");

    auto params = Smudge();
    const Bytes source{255, 0, 0, 255, 0, 0, 255, 255, 0, 255, 0, 255, 255, 255, 0, 255};
    params.smudgeSource = std::make_shared<const SmudgeSource>(SmudgeSource{{2, 2, 4, 1}, source});
    const Color Empty{0, 0, 0, 0};
    const auto before = doc->history.CurrentIndex();
    BrushEngine brush;
    Check(brush.Begin(*doc, params, 2.5f, 2.5f), "pick up merged color through empty translated layer");
    brush.Continue(5.5f, 2.5f);
    brush.End();
    Check(Pixel(*doc, 1, 2) == Empty, "retouch source point is still empty");
    Check(Pixel(*doc, 2, 2) == Red, "visible red lands on the translated retouch target");
    Check(Pixel(*doc, 3, 2) == Color{191, 0, 64, 255}, "red-blue mix uses frozen merged source, not freshly painted retouch pixels");
    Check(Pixel(*doc, 4, 2) == Empty, "selection clips retouch output");
    Check(doc->layers.Find(baseId)->image->Pixels()[((2 * 6 + 3) * 4) + 2] == 255, "underlying blue source is untouched");
    Check(params.smudgeSource->rgba == source, "source snapshot remains immutable");
    Check(doc->history.CurrentIndex() == before + 1 && doc->history.Undo(doc->layers), "one undo for merged retouch");
    Check(Pixel(*doc, 2, 2) == Empty && doc->history.Redo(doc->layers) && Pixel(*doc, 2, 2) == Red,
        "reversible merged retouch");
}
void RejectInvalidMergedSource() {
    auto doc = Fixture();
    auto params = Smudge();
    BrushEngine brush;
    const auto before = doc->history.CurrentIndex();
    params.smudgeSource = std::make_shared<const SmudgeSource>(SmudgeSource{{0, 0, 6, 5}, Bytes(6 * 5 * 4 - 1)});
    Check(!brush.Begin(*doc, params, .5f, .5f) && !brush.Active(), "reject incorrectly sized sample");
    params.smudgeSource = std::make_shared<const SmudgeSource>(SmudgeSource{{-1, 0, 6, 5}, Bytes(6 * 5 * 4)});
    Check(!brush.Begin(*doc, params, .5f, .5f) && !brush.Active(), "reject incorrect source bounds");
    Check(doc->history.CurrentIndex() == before, "bad source has no undo or edit");
    Check(AddMask(*doc), "switch to mask target");
    params.smudgeSource = std::make_shared<const SmudgeSource>(SmudgeSource{{0, 0, 6, 5}, Bytes(6 * 5 * 4)});
    Check(!brush.Begin(*doc, params, .5f, .5f) && !brush.Active(), "merged color never becomes mask coverage");
}

void ShortDragAndPreset() {
    auto doc = Fixture();
    Seed(*doc, 1, 2, Red);
    Commit(*doc, "Seed short drag");
    auto params = Smudge();
    params.spacing = 2;
    params.smudgeStrength = .75f;
    const auto preset = ApplyBrushPreset(params, BrushPreset::FineInk);
    Check(preset.smudge && preset.smudgeStrength == .75f, "presets preserve smudge settings");
    BrushEngine brush;
    Check(brush.Begin(*doc, params, 1.5f, 2.5f), "begin short drag");
    brush.Continue(2.5f, 2.5f);
    brush.End();
    Check(Pixel(*doc, 2, 2) == Color{191, 0, 64, 255}, "endpoint of short drag applies");
}
}

int main() {
    try {
        TransferAndUndo();
        SelectionAndMask();
        TransparentAndCanceled();
        MirroredFootprint();
        AffineCropAndPartialCoverage();
        MergedSourceRetouch();
        RejectInvalidMergedSource();
        ShortDragAndPreset();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
