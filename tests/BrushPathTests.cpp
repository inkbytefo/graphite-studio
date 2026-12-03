#include "core/BrushPath.h"
#include "core/DocumentCommands.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value, const char* detail) {
    if (!value) throw std::runtime_error(detail);
}

using namespace core;
using namespace core::commands;

void SamplingAndLimits() {
    const BrushPath arch{{{{4, 30}, {4, -2}, {36, -2}, {36, 30}}}, .2f, .8f};
    const auto samples = SampleBrushPath(arch);
    Check(samples.size() > 4, "curvature needs subdivisions");
    Check(samples.front().x == 4 && samples.front().y == 30 && samples.front().pressure == .2f,
          "exact start position and pressure");
    Check(samples.back().x == 36 && samples.back().y == 30 && samples.back().pressure == .8f,
          "exact end position and pressure");
    const auto apex = std::ranges::min_element(samples, {}, &BrushPathSample::y);
    Check(std::abs(apex->y - 6.f) < .25f && std::abs(apex->x - 20.f) < .25f &&
          apex->pressure == 1.0f, "symmetric arch and taper midpoint");
    const BrushPath straight{{{{1, 10}, {10, 10}, {30, 10}, {41, 10}}}, .1f, .3f};
    const auto line = SampleBrushPath(straight);
    Check(line.size() == 4 && line[1].pressure == 1.0f && line[2].pressure == 1.0f &&
        line.front().pressure == .1f && line.back().pressure == .3f,
        "a straight cubic still tapers independently at both ends");

    auto invalid = arch;
    invalid.points[0][0] = std::numeric_limits<float>::infinity();
    Check(SampleBrushPath(invalid).empty(), "reject infinite coordinate");
    invalid = arch;
    invalid.points[0][0] = BrushPathCoordinateLimit + 1;
    Check(SampleBrushPath(invalid).empty(), "reject out-of-budget coordinate");
    invalid = arch;
    invalid.endPressure = -1;
    Check(SampleBrushPath(invalid).empty(), "reject invalid pressure");
    invalid = arch;
    invalid.startPressure = std::numeric_limits<float>::quiet_NaN();
    Check(SampleBrushPath(invalid).empty(), "reject non-finite pressure");
    invalid = arch;
    invalid.points.fill({3, 3});
    Check(SampleBrushPath(invalid).empty(), "reject coincident control points");
    const BrushPath loop{{{{10, 10}, {-5, 30}, {24, 30}, {10, 10}}}};
    const auto closed = SampleBrushPath(loop);
    Check(closed.size() > 3 && closed.front().x == closed.back().x && closed.front().y == closed.back().y,
          "equal endpoints do not invalidate a loop with real curvature");
}

void RasterMaskAndUndo() {
    auto doc = Document::Create("Curve test", 48, 40, {0, 0, 0, 0});
    Check(static_cast<bool>(doc), "create document");
    const BrushPath path{{{{4.5f, 30.5f}, {4.5f, 2.5f}, {36.5f, 2.5f}, {36.5f, 30.5f}}}};
    BrushParams ink;
    ink.size = 4;
    ink.hardness = 1;
    ink.color = {1, 0, 0, 1};
    ink.smoothing = 1; // Cubic geometry deliberately bypasses freehand input smoothing.
    const auto alpha = [&](int x, int y) { return doc->layers.Selected()->image->Pixels()[(y * 48 + x) * 4 + 3]; };
    const auto initial = doc->history.CurrentRevision();
    Check(ApplyBrushPath(*doc, path, ink), "paint valid path");
    Check(alpha(4, 30) == 255 && alpha(36, 30) != 0 && alpha(20, 9) == 255 && alpha(20, 30) == 0,
          "paint the curve, not a straight chord");
    Check(doc->history.Undo(doc->layers) && doc->history.CurrentRevision() == initial && alpha(20, 9) == 0,
          "one undo restores raster");
    Check(doc->history.Redo(doc->layers) && alpha(20, 9) == 255, "redo restores the whole curve");

    Check(AddMask(*doc), "add mask");
    auto* selected = doc->layers.Selected();
    doc->layers.Select(selected->id, true);
    Check(SetSelection(*doc, {14, 0, 13, 16}), "restrict selection in canvas coordinates");
    ink.color = {0, 0, 0, 1};
    const auto maskRevision = doc->history.CurrentRevision();
    Check(ApplyBrushPath(*doc, path, ink), "paint selected part of mask");
    const auto mask = [&](int x, int y) { return doc->layers.Selected()->mask->Pixels()[y * 48 + x]; };
    Check(mask(20, 9) == 0 && mask(4, 30) == 255 && alpha(20, 9) == 255, "paint mask only, respecting selection");
    Check(doc->history.Undo(doc->layers) && doc->history.CurrentRevision() == maskRevision && mask(20, 9) == 255,
          "one undo restores mask");
}

void AffineAndWorkLimit() {
    auto doc = Document::Create("Affine curve", 48, 40, {0, 0, 0, 0});
    const auto id = doc->layers.Selected()->id;
    Check(SetLayerTransform(*doc, id, 8, 0, {}), "translate target layer");
    const BrushPath path{{{{12.5f, 20.5f}, {20.5f, 20.5f}, {30.5f, 20.5f}, {38.5f, 20.5f}}}};
    BrushParams ink;
    ink.hardness = 1;
    ink.size = 1;
    Check(ApplyBrushPath(*doc, path, ink), "translated stroke");
    const auto& pixels = doc->layers.Selected()->image->Pixels();
    Check(pixels[(20 * 48 + 4) * 4 + 3] == 255 && pixels[(20 * 48 + 30) * 4 + 3] == 255 &&
          pixels[(20 * 48 + 38) * 4 + 3] == 0, "canvas path maps to local pixels");
    const BrushPath huge{{{{-15000, 23}, {-10000, 23}, {10000, 23}, {15000, 23}}}};
    ink.size = 500;
    ink.spacing = BrushMinSpacing;
    const auto before = doc->history.CurrentRevision();
    Check(!ApplyBrushPath(*doc, huge, ink) && before == doc->history.CurrentRevision(), "reject unbounded brush work");
}
} // namespace

int main() {
    try {
        SamplingAndLimits();
        RasterMaskAndUndo();
        AffineAndWorkLimit();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
