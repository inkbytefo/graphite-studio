#include "core/DocumentCommands.h"
#include "core/Gradient.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace core;
using namespace core::commands;

constexpr std::array<float, 4> Black{0, 0, 0, 1};
constexpr std::array<float, 4> White{1, 1, 1, 1};

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void Sampling() {
    const Gradient line{GradientKind::Linear, 0, 0, 4, 0, Black, White};
    Check(ValidGradient(line), "linear gradient is valid");
    Check(SampleGradient(line, -2, 12) == Black, "linear clamps before start");
    Check(SampleGradient(line, 2, 12) == std::array<float, 4>{.5f, .5f, .5f, 1},
          "linear fraction uses projection onto the drag axis");
    Check(SampleGradient(line, 7, 12) == White, "linear clamps beyond end");

    auto radial = line;
    radial.kind = GradientKind::Radial;
    Check(SampleGradient(radial, 0, 2) == std::array<float, 4>{.5f, .5f, .5f, 1},
          "radial fraction uses Euclidean distance from center");
    Check(SampleGradient(radial, 0, 0) == Black && SampleGradient(radial, 0, 10) == White,
          "radial sampling clamps at center and outside radius");

    auto fade = line;
    fade.start = {1, 0, 0, 1};
    fade.end = {0, 0, 1, 0};
    Check(SampleGradient(fade, 2, 0) == std::array<float, 4>{1, 0, 0, .5f},
          "transparent stops do not bleed their hidden RGB");
    fade.start[3] = 0;
    Check(SampleGradient(fade, 2, 0) == std::array<float, 4>{}, "fully transparent interpolation is stable");
}

void LinearSelectionUndo() {
    auto doc = Document::Create("gradient", 6, 2, {0, 0, 0, 255});
    Check(SelectRectangle(*doc, {1, 0, 4, 1}), "setup selection");
    const auto selection = doc->selection;
    const auto before = doc->layers.Selected()->image->Pixels();
    const auto entries = doc->history.Entries().size();
    const Gradient line{GradientKind::Linear, 1.5f, .5f, 4.5f, .5f, Black, White};
    Check(ApplyGradient(*doc, line), "apply linear gradient");
    const auto painted = doc->layers.Selected()->image->Pixels();
    Check(painted[0] == 0 && painted[4] == 0 && painted[8] == 85 && painted[12] == 170 &&
          painted[16] == 255 && painted[20] == 0 && painted[40] == 0,
          "pixel-center samples are pinned to selection coverage");
    Check(doc->selection == selection && doc->history.Entries().size() == entries + 1,
          "keep selection and commit exactly one undo");
    Check(doc->history.Undo(doc->layers) && doc->layers.Selected()->image->Pixels() == before,
          "undo restores original pixels");
    Check(doc->history.Redo(doc->layers) && doc->layers.Selected()->image->Pixels() == painted,
          "redo restores gradient pixels");
}

void RadialMask() {
    auto doc = Document::Create("mask", 5, 5, {14, 76, 183, 255});
    const auto image = doc->layers.Selected()->image->Pixels();
    Check(AddMask(*doc) && doc->layers.EditingMask(), "setup active white mask");
    const Gradient radial{GradientKind::Radial, 2.5f, 2.5f, 4.5f, 2.5f, Black, White};
    Check(ApplyGradient(*doc, radial), "apply radial gradient to mask");
    const auto& mask = doc->layers.Selected()->mask->Pixels();
    Check(mask[12] == 0 && std::abs(int(mask[13]) - 128) <= 1 && mask[14] == 255 && mask[0] == 255,
          "mask gradient changes grayscale coverage at the expected radius");
    Check(doc->layers.Selected()->image->Pixels() == image, "mask edits do not modify raster pixels");
    Check(doc->history.Undo(doc->layers) && doc->layers.Selected()->mask->Pixels()[12] == 255,
          "undo restores mask coverage");
}

void TransformedCrop() {
    auto doc = Document::Create("transformed", 6, 2, {0, 0, 0, 255});
    const auto id = doc->layers.Selected()->id;
    Check(SetLayerTransform(*doc, id, 2, 0, {}), "translate target layer");
    Check(SetCanvasCrop(*doc, {3, 0, 2, 1}), "limit visible canvas");
    const Gradient line{GradientKind::Linear, 2.5f, .5f, 4.5f, .5f, Black, White};
    Check(ApplyGradient(*doc, line), "apply canvas gradient to translated layer");
    const auto& pixels = doc->layers.Selected()->image->Pixels();
    Check(pixels[0] == 0 && std::abs(int(pixels[4]) - 128) <= 1 && pixels[8] == 255 &&
          pixels[12] == 0 && pixels[28] == 0, "respect crop in translated canvas coordinates");
}

void Rejection() {
    auto doc = Document::Create("invalid", 3, 3, {0, 0, 0, 255});
    const auto revision = doc->history.CurrentRevision();
    Gradient gradient{GradientKind::Linear, 1, 1, 1, 1, Black, White};
    Check(!ValidGradient(gradient) && !ApplyGradient(*doc, gradient), "reject coincident anchors");
    gradient.x1 = 2;
    gradient.y1 = std::numeric_limits<float>::infinity();
    Check(!ValidGradient(gradient) && !ApplyGradient(*doc, gradient), "reject nonfinite anchors");
    gradient.y1 = 1;
    gradient.start[0] = 1.1f;
    Check(!ValidGradient(gradient) && !ApplyGradient(*doc, gradient), "reject invalid color");
    gradient.start[0] = 0;
    gradient.kind = static_cast<GradientKind>(-1);
    Check(!ValidGradient(gradient) && !ApplyGradient(*doc, gradient), "reject unknown kind");
    Check(doc->history.CurrentRevision() == revision && doc->layers.Selected()->image->Pixels()[0] == 0,
          "invalid input cannot change history or pixels");
}
} // namespace

int main() {
    try {
        Sampling();
        LinearSelectionUndo();
        RadialMask();
        TransformedCrop();
        Rejection();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
