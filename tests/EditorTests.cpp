#include "core/BrushEngine.h"
#include "core/BrushLibrary.h"
#include "render2d/Compositor.h"
#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include "core/Image.h"
#ifdef GRAPHITE_LIVE_AGENT
#include "agent/LiveSession.h"
#include "LiveTransport.h"
#include "EditorContract.h"
#include <future>
#include <thread>
#endif
#include "gfx/Device.h"
#include "gfx/Preferences.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
using namespace core;
using namespace render2d;

void Check(bool success, const char* message) {
    if (!success) throw std::runtime_error(message);
}

class Temp {
public:
    Temp() {
        const auto base = std::filesystem::temp_directory_path();
        for (int n = 0; n < 1000; ++n) {
            auto candidate = base / ("graphite-test-" + std::to_string(n));
            if (std::filesystem::create_directory(candidate)) {
                path = std::move(candidate);
                return;
            }
        }
        throw std::runtime_error("Could not create test directory");
    }
    ~Temp() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path;
};

void TestAffineTransform() {
    Temp temp;
    auto doc = Document::Create("Affine", 8, 6, {10, 20, 30, 255});
    auto& stack = doc->layers;
    const auto id = stack.Selected()->id;
    const auto pixels = stack.Selected()->image->Pixels();
    const auto before = doc->history.CurrentRevision();
    Check(!commands::SetLayerTransform(*doc, id, 0, 0, {0, 1, 0, 0, 0}) &&
        doc->history.CurrentRevision() == before, "Reject singular affine");
    const AffineTransform flip{-1, 1, 0, 4, 0};
    Check(commands::SetLayerTransform(*doc, id, 0, 0, flip) && stack.Selected()->image->Pixels() == pixels,
        "Transform preserves source pixels");
    Check(doc->history.Undo(stack) && stack.Selected()->props.affine == AffineTransform{} &&
        doc->history.Redo(stack) && stack.Selected()->props.affine == flip, "Affine applies in one undo");
    Check(commands::SetSelection(*doc, {1, 2, 1, 1}) && commands::AddMask(*doc), "Affine selection-to-mask");
    Check(stack.Selected()->mask->Pixels()[2 * 8 + 6] == 255 &&
        stack.Selected()->mask->Pixels()[2 * 8 + 1] == 0, "Mask stores layer-local pixels");
    Check(commands::SetCanvasCrop(*doc, {1, 1, 4, 4}), "Crop composed transform");
    std::string error;
    auto path = temp.path / "affine.gsp";
    Check(doc->Save(path, error), "Save affine");
    auto reopened = Document::Open(path, error);
    Check(reopened && reopened->layers.CanvasBounds() == Rect{1, 1, 4, 4} &&
        reopened->layers.Selected()->props.affine == flip && reopened->layers.Selected()->image->Pixels() == pixels,
        "Restore affine, crop and original pixels");
}

void TestSelectionComposition() {
    using commands::SelectionMode;
    auto doc = Document::Create("Selection modes", 12, 10, {0, 0, 0, 0});
    Check(commands::SetCanvasCrop(*doc, {1, 1, 9, 7}), "Crop selection canvas");
    Check(commands::SelectRectangle(*doc, {3, 2, 3, 3}) &&
        commands::SelectRectangle(*doc, {4, 3, 3, 3}, SelectionMode::Add), "Add overlapping selection");
    Check(doc->SelectionCoverage(3, 2) == 255 && doc->SelectionCoverage(6, 5) == 255 &&
        doc->SelectionCoverage(3, 5) == 0, "Added coverage is the union");
    Check(commands::SelectRectangle(*doc, {4, 2, 2, 4}, SelectionMode::Intersect) &&
        doc->SelectionCoverage(3, 2) == 0 && doc->SelectionCoverage(4, 3) == 255, "Intersect restricts coverage");
    Check(commands::SelectRectangle(*doc, {5, 4, 1, 2}, SelectionMode::Subtract) &&
        doc->SelectionCoverage(5, 4) == 0 && doc->SelectionCoverage(4, 4) == 255, "Subtract removes operand");
    Check(commands::InvertSelection(*doc) && doc->SelectionCoverage(5, 4) == 255 &&
        doc->SelectionCoverage(4, 4) == 0 && doc->SelectionCoverage(0, 0) == 0, "Invert is crop-relative");
    Check(commands::SelectEllipse(*doc, {2, 2, 5, 5}) &&
        doc->SelectionCoverage(4, 4) == 255 && doc->SelectionCoverage(2, 2) == 0, "Ellipse uses pixel centers");
    Check(commands::SelectRectangle(*doc, {4, 3, 2, 2}) && commands::ResizeSelection(*doc, 1) &&
        doc->selection == Rect{3, 2, 4, 4} && commands::ResizeSelection(*doc, -1) &&
        doc->selection == Rect{4, 3, 2, 2}, "Expand then contract a rectangular selection");
    Check(commands::FeatherSelection(*doc, 1), "Feather before composition");
    const auto half = doc->SelectionCoverage(3, 3);
    Check(half > 0 && half < 255 &&
        commands::SelectRectangle(*doc, {3, 3, 1, 1}, SelectionMode::Intersect) &&
        doc->SelectionCoverage(3, 3) == half && commands::AddMask(*doc) &&
        doc->layers.Selected()->mask->Pixels()[3 * 12 + 3] == half, "Preserve fractional mask coverage");
}

void TestSnapshotTransfer() {
    Temp temp;
    const auto path = temp.path / "tiled.gsp";
    auto doc = Document::Create("Snapshot", 131, 130, {10, 20, 30, 255});
    auto* layer = doc->layers.Selected();
    auto& raw = layer->image->Pixels();
    for (int y = 0; y < 130; ++y)
        for (int x = 0; x < 131; ++x) {
            auto* pixel = raw.data() + (y * 131 + x) * 4;
            pixel[0] = static_cast<unsigned char>(x);
            pixel[1] = static_cast<unsigned char>(y);
        }
    layer->image->Changed({0, 0, 131, 130});
    commands::Commit(*doc, "Fill source pixels");
    Check(commands::AddMask(*doc), "Create tiled file mask");
    const auto golden = doc->layers.Capture();
    const auto snapshot = doc->CaptureSaveSnapshot();
    Check(commands::SetCanvasCrop(*doc, {2, 3, 53, 57}), "Create newer revision");
    std::string error;
    int last = 0;
    Check(Document::WriteSnapshot(snapshot, path, error, true, [&](TransferProgress event) {
        Check(event.percent >= last, "Progress is monotonic");
        last = event.percent;
        return true;
    }) && last >= 98, "Stream independent source revision");
    doc->RecordSnapshotSave(path, snapshot.revision);
    Check(doc->Dirty(), "Newer edits are not marked as saved");
    const auto old = Document::Open(path, error);
    Check(old && old->layers.CanvasBounds() == old->layers.SourceBounds() &&
        *old->layers.At(0)->image->Capture()->at(8) == *golden.layers[0].image->at(8) &&
        *old->layers.At(0)->mask->Capture()->at(8) == *golden.layers[0].mask->at(8),
        "Restore ragged tiles and prior metadata");
    const auto current = doc->CaptureSaveSnapshot();
    Check(!Document::WriteSnapshot(current, path, error, true, [](TransferProgress event) { return event.percent < 40; }),
        "Cancel during file serialization");
    Check(!Document::WriteSnapshot(current, path, error, true, [](TransferProgress event) { return !event.publishing; }),
        "Cancel before publishing");
    const auto preserved = Document::Open(path, error);
    Check(preserved && preserved->layers.CanvasBounds() == preserved->layers.SourceBounds(), "Old file preserved");
    Check(!Document::WriteSnapshot(current, path, error, false), "An unconfirmed target cannot be overwritten");
    Check(std::distance(std::filesystem::directory_iterator(temp.path), std::filesystem::directory_iterator{}) == 1,
        "Cancelled jobs remove staging files");

    const auto png = temp.path / "cancelled.png";
    Check(!WriteCompositeFile({1, 1, {11, 22, 33, 255}}, 300, png, error, true,
        [](TransferProgress event) { return !event.publishing; }) && !std::filesystem::exists(png),
        "Cancel encoded output before publish");
    Check(WriteCompositeFile({1, 1, {11, 22, 33, 255}}, 300, png, error), "Publish encoded output");
    Check(!WriteCompositeFile({1, 1, {99, 22, 33, 255}}, 300, png, error, false),
        "A late-created export path requires confirmation");
    Image exported;
    Check(exported.LoadFromFile(PathText(png)) && exported.GetPixels()[0] == 11, "No-clobber export preserves old pixels");
}

void TestCanvasCrop() {
    Temp temp;
    auto doc = Document::Create("Crop", 8, 6, {10, 20, 30, 255});
    auto& layers = doc->layers;
    const Rect original{0, 0, 8, 6}, crop{2, 1, 4, 3};
    const auto source = layers.Selected()->image->Pixels();
    const auto revision = doc->history.CurrentRevision();
    Check(!commands::SetCanvasCrop(*doc, {-1, 0, 3, 3}) &&
        !commands::SetCanvasCrop(*doc, {7, 5, 3, 2}) &&
        doc->history.CurrentRevision() == revision, "Reject invalid crop without committing history");
    Check(commands::SetCanvasCrop(*doc, crop) && layers.CanvasBounds() == crop, "Apply crop metadata");
    Check(layers.Width() == 8 && layers.Height() == 6 && layers.Selected()->image->Pixels() == source, "Preserve source pixels");
    Check(doc->history.Undo(layers) && layers.CanvasBounds() == original, "Undo crop");
    Check(doc->history.Redo(layers) && layers.CanvasBounds() == crop, "Redo crop");
    const auto path = temp.path / "crop.gsp";
    std::string error;
    Check(doc->Save(path, error), "Save crop project");
    auto reopened = Document::Open(path, error);
    Check(reopened && reopened->layers.CanvasBounds() == crop, "Restore crop bounds from project");
    Check(commands::ResetCanvasCrop(*reopened) && reopened->layers.CanvasBounds() == original &&
        reopened->layers.Selected()->image->Pixels() == source, "Reveal retained source after reopen");

    Check(commands::SetSelection(*doc, original) && commands::ClearSelectionPixels(*doc), "Clear visible selection");
    const auto& pixels = layers.Selected()->image->Pixels();
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 8; ++x) {
            const bool visible = x >= 2 && x < 6 && y >= 1 && y < 4;
            Check(pixels[(y * 8 + x) * 4 + 3] == (visible ? 0 : 255), "Clear crossed the retained crop edge");
        }

    BrushEngine brush;
    BrushParams paint;
    paint.size = 5;
    paint.color = {1, 0, 0, 1};
    Check(brush.Begin(*doc, paint, 2.5f, 1.5f), "Paint beside crop edge");
    brush.End();
    Check(pixels[0] == 10 && pixels[(1 * 8 + 1) * 4] == 10 && pixels[(1 * 8 + 2) * 4] != 0,
        "Brush must change visible pixels without touching retained hidden pixels");
}

void TestBrushDynamics() {
    BrushEngine engine;
    BrushParams params;
    params.size = 12;
    params.hardness = 1;
    const auto doc = Document::Create("Brush dynamics", 40, 30, {0, 0, 0, 0});
    const auto alpha = [&](int x, int y) {
        return doc->layers.Selected()->image->Pixels()[(y * 40 + x) * 4 + 3];
    };
    Check(engine.Begin(*doc, params, 9.5f, 9.5f, 0.25f), "Pressure dab");
    engine.End();
    Check(alpha(9, 9) == 63 && alpha(13, 9) == 0, "Pressure affects opacity and diameter");
    Check(engine.Begin(*doc, params, 26.5f, 9.5f), "Legacy mouse dab");
    engine.End();
    Check(alpha(26, 9) == 255 && alpha(30, 9) == 255, "Mouse defaults to full pressure");
    Check(engine.Begin(*doc, params, 9.5f, 24.5f, 0), "Zero pressure");
    engine.End();
    Check(alpha(9, 24) == 0, "No zero-pressure mark");
    params.pressureSize = false;
    params.pressureOpacity = false;
    params.flow = 0.5f;
    params.tip = BrushTip::Square;
    Check(engine.Begin(*doc, params, 27.5f, 23.5f, 0.2f), "Square low-flow dab");
    engine.End();
    Check(alpha(32, 28) == 127, "Square corners, flow and pressure switches");
    Check(doc->history.Undo(doc->layers) && alpha(32, 28) == 0, "Dynamic stroke is one undo");

    BrushParams variable;
    variable.size = 1;
    variable.hardness = 1;
    variable.spacing = 2;
    variable.pressureSize = false;
    Check(engine.Begin(*doc, variable, 1.5f, 2.5f, 0), "Start zero-pressure trajectory");
    engine.Continue(11.5f, 2.5f, 1);
    engine.End();
    Check(alpha(1, 2) == 0 && alpha(5, 2) == 102 && alpha(6, 2) == 0 && alpha(11, 2) == 255,
        "Pressure interpolates across spaced dabs");
    Check(engine.Begin(*doc, variable, 19.5f, 2.5f, 0), "Start light stationary tap");
    engine.Continue(19.5f, 2.5f, 0.5f);
    engine.End();
    Check(alpha(19, 2) == 127, "A stationary pen can ramp pressure without moving");

    const auto* liner = FindBuiltinBrush("fine-liner");
    Check(liner != nullptr, "Discover the Studio Fine Liner");
    params = liner->params;
    // Isolate the smoothing check from the selected recipe's creative dynamics.
    params.dynamics = {};
    Check(params.tip == BrushTip::Round && params.hardness >= .95f, "Built-in brush preset");
    params.size = 3;
    params.smoothing = 0.8f;
    params.spacing = 0.4f;
    Check(engine.Begin(*doc, params, 2.5f, 17.5f), "Smooth stroke");
    engine.Continue(37.5f, 17.5f);
    engine.End();
    Check(alpha(37, 17) > 0, "Smoothing settles to the final position");
}

void TestHistory() {
    auto doc = Document::Create("Test", 256, 128, {255, 255, 255, 255});
    auto& layers = doc->layers;
    auto& history = doc->history;
    const auto baseId = layers.Selected()->id;
    Check(commands::AddLayer(*doc, LayerKind::Raster), "Add raster");
    const auto paintId = layers.Selected()->id;
    Check(history.Undo(layers) && layers.Count() == 1 && layers.Selected()->id == baseId, "Undo creation");
    Check(history.Redo(layers) && layers.Count() == 2 && layers.Selected()->id == paintId, "Redo creation");
    auto* current = layers.Selected();
    const auto initialBytes = history.RetainedBytes();
    current->props.opacity = 0.45f;
    commands::Commit(*doc, "Opacity");
    Check(history.RetainedBytes() == initialBytes, "Metadata edit duplicates pixels");
    Check(history.Undo(layers) && layers.Selected() == current && current->props.opacity == 1.0f, "Undo opacity");
    Check(history.Redo(layers) && current->props.opacity == 0.45f, "Redo opacity");
    Check(commands::Reorder(*doc, paintId, 0) && layers.At(0)->id == paintId, "Reorder");
    Check(history.Undo(layers) && layers.At(1)->id == paintId, "Undo reorder");

    BrushEngine brush;
    BrushParams params;
    params.size = 3.0f;
    params.hardness = 1;
    params.color = {1, 0, 0, 1};
    doc->selection = {3, 3, 6, 6};
    Check(brush.Begin(*doc, params, 4.5f, 4.5f), "Start brush");
    brush.Continue(16.5f, 4.5f);
    brush.End();
    Check(!history.CanRedo(), "New stroke retains obsolete redo");
    const auto opacity = [&](int x, int y) { return current->image->Pixels()[(y * 256 + x) * 4 + 3]; };
    Check(opacity(4, 4) == 255 && opacity(11, 4) == 0, "Brush ignores selection");
    Check(history.RetainedBytes() - initialBytes == 64 * 64 * 4, "Small stroke did not share untouched tiles");
    Check(history.Undo(layers) && opacity(4, 4) == 0, "Undo brush");
    Check(history.Redo(layers) && opacity(4, 4) == 255, "Redo brush");
    Check(brush.Begin(*doc, params, 6.5f, 6.5f), "Start cancelled brush");
    const auto revision = history.CurrentRevision();
    brush.End(true);
    Check(opacity(6, 6) == 0 && history.CurrentRevision() == revision, "Cancelled brush changed document");
    current->props.locked = true;
    commands::Commit(*doc, "Lock");
    Check(!brush.Begin(*doc, params, 6.5f, 6.5f), "Paint on locked layer");
    Check(!commands::DeleteLayer(*doc), "Delete locked layer");
    for (int n = 0; n < 60; ++n) {
        current->props.x = n + 1;
        commands::Commit(*doc, "Move");
    }
    Check(history.Entries().size() == HistoryManager::StateLimit, "History state cap");
}

void TestBatch() {
    auto doc = Document::Create("Batch", 16, 16, {100, 120, 140, 255});
    auto& stack = doc->layers;
    const auto original = stack.Capture();
    Check(!commands::RunBatch(*doc, "Discard", [&] {
        commands::SetSelection(*doc, {2, 3, 5, 6});
        commands::AddLayer(*doc, LayerKind::Raster);
        commands::AddMask(*doc);
        Check(!doc->history.Undo(stack), "Undo inside transaction");
        return false;
    }), "Failed batch should report rollback");
    Check(original.layers == stack.Capture().layers && doc->selection.Empty() &&
        doc->history.Entries().size() == 1, "Rolled back layers, selection and history");
    Check(commands::RunBatch(*doc, "Levels with mask", [&] {
        if (!commands::AddLayer(*doc, LayerKind::Levels)) return false;
        auto* layer = stack.Selected();
        auto props = layer->props;
        props.blackPoint = 0.2f;
        props.whitePoint = 0.8f;
        props.gamma = 1.25f;
        return commands::UpdateLayer(*doc, layer->id, props, "Levels") && commands::AddMask(*doc);
    }), "Commit batch");
    Check(doc->history.Entries().size() == 2 && doc->history.Entries().back().name == "Levels with mask",
        "Batch should create exactly one history entry");
    Check(doc->history.Undo(stack) && stack.Count() == 1, "Undo batch");
    Check(doc->history.Redo(stack) && stack.Count() == 2 && stack.Selected()->mask &&
        stack.Selected()->props.gamma == 1.25f, "Redo batch");
    Temp temp;
    const auto path = temp.path / "levels.gsp";
    std::string error;
    Check(doc->Save(path, error, false), "Save v2");
    Check(!doc->Save(path, error, false), "No-clobber save");
    auto reopened = Document::Open(path, error);
    Check(reopened && reopened->layers.Selected()->props == stack.Selected()->props &&
        reopened->layers.Selected()->mask->Pixels() == stack.Selected()->mask->Pixels(), "Levels project round trip");
}

void TestCoverage() {
    Raster raster(65, 65, 4);
    Check(!raster.HasCoverage(), "Empty raster coverage");
    const auto empty = raster.Capture();
    raster.Pixels().back() = 255;
    raster.Changed({64, 64, 1, 1});
    Check(raster.HasCoverage(), "Dirty last tile coverage");
    auto painted = raster.Capture();
    raster.Restore(empty);
    Check(!raster.HasCoverage(), "Undo restored empty coverage");
    raster.Restore(painted);
    Check(raster.HasCoverage(), "Redo restored painted coverage");
}

void TestSelectionAndRecovery() {
    auto doc = Document::Create("Test", 20, 20, {6, 20, 180, 255});
    auto& stack = doc->layers;
    const std::array<CurvePoint, 3> triangle{{{3, 3}, {16, 3}, {3, 16}}};
    Check(commands::SelectPolygon(*doc, triangle), "Select polygon");
    Check(doc->SelectionCoverage(4, 4) == 255 && doc->SelectionCoverage(13, 13) == 0, "Polygon boundaries");
    Check(commands::FeatherSelection(*doc, 2), "Feather polygon");
    Check(doc->SelectionCoverage(2, 4) > 0 && doc->SelectionCoverage(2, 4) < 255, "Feather coverage");
    const auto selected = doc->selectionPixels;
    Check(!commands::RunBatch(*doc, "Rollback coverage", [&] {
        commands::SetSelection(*doc, {});
        return false;
    }) && doc->selectionPixels == selected, "Rollback selection coverage");
    Check(commands::AddMask(*doc) && stack.Selected()->mask->Pixels()[4 * 20 + 2] == doc->SelectionCoverage(2, 4),
        "Feathered selection to mask");
    Bytes pixels(20 * 20 * 4);
    pixels[3] = 255;
    pixels[0] = 42;
    Check(commands::SelectColor(*doc, pixels, {42, 0, 0}, 0) && doc->selection == Rect{0, 0, 1, 1},
        "Single opaque color match");
    Check(!commands::SelectColor(*doc, pixels, {90, 0, 0}, 0) && doc->selection == Rect{0, 0, 1, 1},
        "Unmatched selection preserves previous scope");

    Check(commands::SetPrintResolution(*doc, 300), "Set 300 PPI");
    Check(doc->history.Undo(stack) && stack.ResolutionPpi() == LayerStack::DefaultPpi, "Undo print resolution");
    Check(doc->history.Redo(stack) && stack.ResolutionPpi() == 300, "Redo print resolution");
    Check(commands::AddLayer(*doc, LayerKind::Curves), "Add Curves");
    auto props = stack.Selected()->props;
    props.curve = {{0.0f, 0.0f}, {0.45f, 0.7f}, {1.0f, 1.0f}};
    Check(commands::UpdateLayer(*doc, stack.Selected()->id, props, "Curve"), "Set curve");
    Check(commands::AddLayer(*doc, LayerKind::BlackWhite), "Add channel mix");
    auto mix = stack.Selected()->props;
    mix.mix = {1, 0, 0};
    Check(commands::UpdateLayer(*doc, stack.Selected()->id, mix, "Black & White"), "Set channel weights");
    Temp temp;
    const auto path = temp.path / "recovery.gsp";
    std::string error;
    Check(doc->SaveCopy(path, error) && doc->Dirty() && doc->Path().empty(), "Recovery should not mark document saved");
    auto restored = Document::Recover(path, error);
    Check(restored && restored->Dirty() && restored->Path().empty(), "Recover opens untitled dirty copy");
    Check(restored->layers.ResolutionPpi() == 300 && restored->layers.At(1)->props == props &&
        restored->layers.At(2)->props == mix, "Recovery round trip for print and tone metadata");
    std::ifstream version(path, std::ios::binary);
    version.seekg(8);
    Check(version.get() == 4 && restored->layers.At(1)->props.channelCurves ==
        std::array<ToneCurve, 3>{IdentityToneCurve, IdentityToneCurve, IdentityToneCurve},
        "Version 4 RGB master curve is conserved and independent curves default to identity");
}

void TestProject() {
    Temp temp;
    auto doc = Document::Create("Katmanlı çalışma", 7, 3, {100, 150, 220, 255});
    auto& layers = doc->layers;
    Check(commands::AddLayer(*doc, LayerKind::BrightnessContrast), "Add adjustment");
    auto* adj = layers.Selected();
    adj->props.brightness = 0.25f;
    adj->props.contrast = -0.3f;
    adj->props.opacity = 0.5f;
    doc->selection = {2, 1, 2, 1};
    Check(commands::AddMask(*doc), "Make mask from selection");
    Check(adj->mask->Pixels()[7 + 2] == 255 && adj->mask->Pixels()[0] == 0, "Mask extent");
    BrushEngine brush;
    BrushParams params;
    params.size = 1;
    params.color = {0, 0, 0, 1};
    Check(brush.Begin(*doc, params, 2.5f, 1.5f), "Start adjustment mask brush");
    brush.End();
    Check(adj->mask->Pixels()[7 + 2] == 0, "Mask brush failed");
    Check(doc->history.Undo(layers) && adj->mask->Pixels()[7 + 2] == 255, "Undo adjustment mask brush");
    Check(commands::InvertMask(*doc) && adj->mask->Pixels()[0] == 255, "Invert mask");
    Check(doc->history.Undo(layers) && adj->mask->Pixels()[0] == 0, "Undo mask invert");
    Check(commands::RemoveMask(*doc) && !adj->mask, "Remove mask");
    Check(doc->history.Undo(layers) && adj->mask, "Restore mask");
    std::string error;
    const auto file = temp.path / PathFromText("katmanlı.gsp");
    Check(doc->Dirty() && doc->Save(file, error) && !doc->Dirty(), "Save layered project");
    adj->props.locked = true;
    commands::Commit(*doc, "Lock");
    Check(doc->Dirty(), "Dirty after edit");
    Check(doc->history.Undo(layers) && !doc->Dirty(), "Undo to saved revision");
    Check(doc->history.Redo(layers) && doc->Dirty(), "Redo from saved revision");
    Check(doc->Save(file, error), "Replace existing project");
    auto saved = Document::Open(file, error);
    Check(saved && !saved->Dirty() && saved->Name() == doc->Name(), "Reload saved project");
    Check(saved->layers.Count() == 2 && saved->layers.SelectedIndex() == 1, "Restore layer order");
    Check(saved->layers.At(0)->image->Pixels() == layers.At(0)->image->Pixels(), "Restore source pixels");
    Check(saved->layers.At(1)->props == adj->props &&
        saved->layers.At(1)->mask->Pixels() == adj->mask->Pixels(), "Restore adjustment and mask");

    const auto truncated = temp.path / "truncated.gsp";
    std::filesystem::copy_file(file, truncated);
    std::filesystem::resize_file(truncated, 12);
    Check(!Document::Open(truncated, error), "Accept truncated project");
    const auto future = temp.path / "future.gsp";
    std::filesystem::copy_file(file, future);
    std::fstream stream(future, std::ios::binary | std::ios::in | std::ios::out);
    stream.seekp(8);
    stream.put('\x7f');
    stream.close();
    Check(!Document::Open(future, error), "Accept unknown project version");
    Check(!Document::Create("Invalid", 8192, 8192, {0, 0, 0, 0}), "Oversized canvas");
    Check(!doc->Save(temp.path / "missing" / "test.gsp", error) && doc->Path() == file, "Failed save changed path");
    auto savedAgain = Document::Open(file, error);
    Check(savedAgain && savedAgain->layers.At(1)->props.locked, "Failed save damaged the project");
}

void TestPopulatedGroupLifecycle() {
    Temp temp;
    auto doc = Document::Create("Group lifecycle", 4, 3, {0, 0, 0, 0});
    auto& stack = doc->layers;
    const auto background = stack.Selected()->id;
    const auto add = [&](const char* name, LayerKind kind, std::uint64_t parent = 0) {
        LayerProperties p{name};
        p.kind = kind;
        p.parent = parent;
        auto* layer = stack.Insert(stack.Count(), std::move(p));
        Check(layer != nullptr, "Insert group fixture layer");
        return layer->id;
    };
    const auto source = add("Source", LayerKind::Group);
    const auto nested = add("Nested", LayerKind::Group, source);
    const auto base = add("Base", LayerKind::Raster, nested);
    const auto clip = add("Clip", LayerKind::Raster, nested);
    Check(commands::SetClipping(*doc, clip, true), "Set nested clipping chain");
    const auto target = add("Destination", LayerKind::Group);
    const auto anchor = add("Anchor", LayerKind::Raster, target);
    stack.Select(source);
    Check(commands::AddMask(*doc), "Add masked source group");
    stack.Find(source)->mask->Pixels()[0] = 76;
    stack.Find(source)->mask->Changed({0, 0, 1, 1});
    stack.Find(base)->image->Pixels()[0] = 88;
    stack.Find(base)->image->Changed({0, 0, 1, 1});
    commands::Commit(*doc, "Fixture");
    const auto beforeCopy = doc->history.Entries().size();
    Check(commands::Duplicate(*doc), "Duplicate populated subtree");
    auto* copy = stack.Selected();
    const auto clone = copy->id;
    const auto nestedCopy = stack.At(stack.Children(clone).at(0))->id;
    const auto children = stack.Children(nestedCopy);
    const auto baseCopy = stack.At(children.at(0))->id, clipCopy = stack.At(children.at(1))->id;
    Check(doc->history.Entries().size() == beforeCopy + 1 && stack.Count() == 11 &&
        clone != source && nestedCopy != nested && baseCopy != base && clipCopy != clip,
        "Clone subtree uses new IDs in one history entry");
    Check(copy->mask.get() != stack.Find(source)->mask.get() && copy->mask->Pixels()[0] == 76 &&
        stack.Find(clipCopy)->props.clipped && stack.Find(baseCopy)->image->Pixels()[0] == 88, "Copy masks, raster and internal clipping");
    copy->mask->Pixels()[0] = 21;
    copy->mask->Changed({0, 0, 1, 1});
    Check(stack.Find(source)->mask->Pixels()[0] == 76, "Copied mask is independently editable");
    Check(doc->history.Undo(stack) && !stack.Find(clone) && doc->history.Redo(stack) && stack.Find(clone),
        "Undo and redo subtree copy atomically");

    auto props = stack.Find(clipCopy)->props;
    props.locked = true;
    Check(commands::UpdateLayer(*doc, clipCopy, props, "Lock child"), "Lock nested child");
    const auto lockedRevision = doc->history.CurrentRevision();
    Check(!commands::DeleteLayer(*doc, clone) && !commands::Reparent(*doc, clone, target) &&
        doc->history.CurrentRevision() == lockedRevision, "Locked descendant blocks subtree destruction or move");
    props.locked = false;
    Check(commands::UpdateLayer(*doc, clipCopy, props, "Unlock child"), "Unlock child");

    using enum LayerPlacement;
    const auto moveCount = doc->history.Entries().size();
    const std::array ids{clipCopy, clone, source};
    Check(commands::MoveLayers(*doc, ids, {anchor, Above}) == LayerTreeError::None,
        "Move selected roots relative to explicit sibling; discard overlapping descendants");
    const auto placed = stack.Children(target);
    Check(placed.size() == 3 && stack.At(placed[0])->id == anchor &&
        stack.At(placed[1])->id == source && stack.At(placed[2])->id == clone &&
        stack.Find(clipCopy)->props.parent == nestedCopy &&
        doc->history.Entries().size() == moveCount + 1, "Multi-move preserves stable stacking order and hierarchy");
    Check(commands::MoveLayers(*doc, std::array{baseCopy}, {target, Into}) == LayerTreeError::ClippingChain,
        "Do not silently orphan an existing clipping chain");
    Check(commands::MoveLayers(*doc, std::array{target}, {nestedCopy, Into}) == LayerTreeError::InvalidTarget,
        "Reject a cycle");
    Check(commands::DeleteLayer(*doc, clone) && !stack.Find(clone) && !stack.Find(clipCopy) &&
        stack.Find(source) && stack.Find(background), "Delete only the requested subtree");
    Check(doc->history.Undo(stack) && stack.Find(clone) && stack.Find(clipCopy), "Undo subtree deletion atomically");

    std::string error;
    const auto path = temp.path / "group-lifecycle.gsp";
    Check(doc->Save(path, error), "Save moved group tree");
    auto reopened = Document::Open(path, error);
    Check(reopened && reopened->layers.Count() == 11, "Reopen cloned hierarchy");
    const auto& restored = reopened->layers;
    const auto roots = restored.Children(0);
    const auto restoredTarget = restored.At(roots.back())->id;
    const auto restoredSiblings = restored.Children(restoredTarget);
    Check(restoredSiblings.size() == 3 && restored.At(restoredSiblings[2])->mask->Pixels()[0] == 76,
        "Reopened move retained masks and sibling order");
}

void TestLayerTreeGuards() {
    auto doc = Document::Create("Layer tree guards", 1, 1, {0, 0, 0, 0});
    auto& stack = doc->layers;
    const auto initial = stack.Selected()->id;
    Check(stack.ValidateDelete(initial) == LayerTreeError::LastLayer, "Reject removing last layer");
    const auto add = [&](LayerKind kind, std::uint64_t parent = 0) {
        LayerProperties props{"Fixture"};
        props.kind = kind;
        props.parent = parent;
        return stack.Insert(stack.Count(), std::move(props))->id;
    };
    const auto outer = add(LayerKind::Group);
    const auto inner = add(LayerKind::Group, outer);
    auto target = add(LayerKind::Group, inner);
    for (int d = 0; d < 2; ++d) target = add(LayerKind::Group, target);
    Check(stack.ValidateMove(std::array{initial}, {target, LayerPlacement::Into}) == LayerTreeError::DepthLimit,
        "Depth preflight covers the entire destination chain");
    stack.Find(inner)->props.locked = true;
    Check(stack.ValidateMove(std::array{initial}, {inner, LayerPlacement::Into}) == LayerTreeError::Locked &&
        stack.ValidateDuplicate(target) == LayerTreeError::Locked, "Locked ancestor guards destination and structure");
    Check(stack.ValidateMove(std::array{outer}, {0, LayerPlacement::Into}) == LayerTreeError::Locked,
        "Locked descendants guard tree order");
    stack.Find(inner)->props.locked = false;
    Check(stack.ValidateMove(std::array{outer}, {0, LayerPlacement::Into}) == LayerTreeError::NoChange,
        "No history for identical sibling order even when descendants are physically interleaved");
    const auto clip = add(LayerKind::Raster);
    Check(commands::SetClipping(*doc, clip, true), "Add external clipping dependent");
    Check(stack.ValidateDelete(outer) == LayerTreeError::ClippingChain, "Do not delete a surviving layer's clipping base");
    Check(commands::Duplicate(*doc, outer), "Clone group beside chain");
    const auto root = stack.Children(0);
    Check(root.size() == 4 && stack.At(root[1])->id == outer && stack.At(root[2])->id == clip &&
        stack.At(root[3])->id == stack.Selected()->id, "Cloned base does not steal original clipped followers");
    while (stack.Count() < LayerStack::LayerLimit) add(LayerKind::Raster);
    Check(stack.ValidateDuplicate(outer) == LayerTreeError::Capacity, "Preflight aggregate tree count capacity");
}

void TestLayerOrganization() {
    Temp temp;
    auto doc = Document::Create("Layer tree", 2, 1, {0, 0, 0, 0}, 300);
    auto& stack = doc->layers;
    const auto background = stack.Selected()->id;
    Check(commands::AddLayer(*doc, LayerKind::Raster, "Ink"), "Add ink");
    const auto ink = stack.Selected()->id;
    Check(commands::AddLayer(*doc, LayerKind::Curves, "Tone"), "Add tone");
    const auto tone = stack.Selected()->id;
    Check(commands::SetClipping(*doc, tone, true), "Clip adjustment to ink");
    Check(stack.SelectMany(std::array{ink, tone}) && commands::GroupSelection(*doc, "Print"), "Group selected layers");
    const auto group = stack.Selected()->id;
    Check(commands::GroupSelection(*doc, "Study"), "Nest group");
    const auto outer = stack.Selected()->id;
    Check(!commands::Reparent(*doc, outer, group) && !commands::Reparent(*doc, ink, background),
        "Reject cycle and raster parent");
    Check(stack.SelectMany(std::array{ink, tone}), "Select two grouped layers");
    std::string error;
    const auto path = temp.path / "hierarchy.gsp";
    Check(doc->Save(path, error), "Save hierarchy");
    auto saved = Document::Open(path, error);
    Check(saved && saved->layers.ResolutionPpi() == 300 && saved->layers.MultiSelected().size() == 2,
        "Restore PPI and multiple selected layers");
    const auto& restored = saved->layers;
    Check(restored.At(1)->props.parent == restored.At(3)->id &&
        restored.At(2)->props.clipped && restored.At(2)->props.parent == restored.At(3)->id &&
        restored.At(3)->props.parent == restored.At(4)->id, "Restore clipping and nested group references");
    Check(commands::Ungroup(*doc, group) && stack.Find(ink)->props.parent == outer &&
        stack.Find(tone)->props.parent == outer && stack.Sibling(ink, 1) == stack.Index(tone),
        "Ungroup keeps child order");
    Check(doc->history.Undo(stack) && stack.Find(ink)->props.parent == group &&
        doc->history.Redo(stack) && stack.Find(ink)->props.parent == outer, "Undo and redo ungroup");
}

void TestClippingGpu() {
    auto doc = Document::Create("Clipping GPU", 3, 1, {0, 0, 0, 0});
    auto& stack = doc->layers;
    LayerProperties baseProps{"Base"};
    auto* base = stack.Insert(1, baseProps, {255, 0, 0, 128, 255, 0, 0, 255, 0, 0, 0, 0});
    LayerProperties overlayProps{"Overlay"};
    auto* overlay = stack.Insert(2, overlayProps, {0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255});
    Check(commands::SetClipping(*doc, overlay->id, true), "Clip overlay");
    Check(stack.SelectMany(std::array{base->id, overlay->id}) && commands::GroupSelection(*doc, "Ink"),
        "Place clipping chain inside group");
    Check(commands::GroupSelection(*doc, "Outer"), "Nest clipping chain");
    const auto outer = stack.Selected()->id;
    auto props = stack.Selected()->props;
    props.opacity = 0.5f;
    Check(commands::UpdateLayer(*doc, outer, props, "Group opacity") &&
        commands::SetSelection(*doc, {0, 0, 1, 1}) && commands::AddMask(*doc), "Mask outer group");
    Compositor compositor;
    Check(compositor.Init(), "Compile hierarchical compositor");
    using Pixel = std::array<unsigned char, 4>;
    Check(compositor.Sample(stack, 0, 0) == Pixel{0, 0, 255, 64}, "Clipping preserves fractional base alpha");
    Check(compositor.Sample(stack, 1, 0) == Pixel{0, 0, 0, 0}, "Group mask hides clipped content");
    Check(commands::RemoveMask(*doc), "Remove group mask");
    Check(compositor.Sample(stack, 1, 0) == Pixel{0, 0, 255, 128}, "Outer opacity applies once");
    Check(compositor.Sample(stack, 2, 0) == Pixel{0, 0, 0, 0}, "Clipping never expands base coverage");
    baseProps.visible = false;
    baseProps.parent = base->props.parent;
    Check(commands::UpdateLayer(*doc, base->id, baseProps, "Hide base") &&
        compositor.Sample(stack, 0, 0) == Pixel{0, 0, 0, 0}, "Hidden base hides clipping chain");
}

void TestGroupCloneGpu() {
    auto doc = Document::Create("Masked clone GPU", 3, 1, {0, 0, 0, 0});
    auto& stack = doc->layers;
    LayerProperties groupProps{"Group"};
    groupProps.kind = LayerKind::Group;
    groupProps.opacity = 0.5f;
    auto* group = stack.Insert(1, groupProps, {}, {255, 128, 0});
    LayerProperties base{"Base"};
    base.parent = group->id;
    stack.Insert(2, base, {255, 0, 0, 128, 255, 0, 0, 255, 255, 0, 0, 255});
    LayerProperties clip{"Clip"};
    clip.parent = group->id;
    clip.clipped = true;
    stack.Insert(3, clip, {0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255});
    Compositor compositor;
    Check(compositor.Init(), "Compile GPU for cloned group");
    const auto before = compositor.ReadPixels(stack);
    Check(before[2] == 255 && before[3] == 64 && before[7] == 64 && before[11] == 0,
        "Fixture shows clipped RGB, opacity and independent mask coverage");
    Check(commands::Duplicate(*doc, group->id), "Clone masked group for GPU comparison");
    auto props = group->props;
    props.visible = false;
    Check(commands::UpdateLayer(*doc, group->id, props, "Isolate cloned group") &&
        compositor.ReadPixels(stack) == before, "Cloned group reproduces isolated composite exactly");
}

void TestGroupMergeGpu() {
    auto doc = Document::Create("Group merge GPU", 2, 1, {0, 0, 0, 0});
    auto& stack = doc->layers;
    const auto transparent = stack.Selected()->id;
    LayerProperties groupProps{"Group"};
    groupProps.kind = LayerKind::Group;
    groupProps.opacity = 0.5f;
    auto* group = stack.Insert(1, groupProps, {}, {255, 0});
    const auto groupId = group->id;
    LayerProperties lower{"Lower"};
    lower.parent = groupId;
    const auto base = stack.Insert(2, lower, {255, 0, 0, 128, 255, 0, 0, 255})->id;
    LayerProperties upper{"Upper"};
    upper.parent = groupId;
    upper.clipped = true;
    stack.Insert(3, upper, {0, 0, 255, 255, 0, 0, 255, 255});
    LayerProperties hidden{"Hidden"};
    hidden.visible = false;
    const auto hiddenId = stack.Insert(4, hidden, {128, 128, 128, 255, 0, 0, 0, 0})->id;
    commands::Commit(*doc, "Fixture");
    Compositor compositor;
    Check(compositor.Init(), "Initialize group flatten compositor");
    const auto expected = compositor.ReadPixels(stack);
    stack.Select(groupId);
    const auto oldRevision = stack.Revision();
    Check(!commands::Ungroup(*doc, groupId), "Styled group cannot silently discard effects");
    const auto preview = compositor.PreviewUngroup(*doc, groupId, 64);
    Check(preview.width == 2 && preview.pixels != expected && stack.Revision() == oldRevision,
        "Ungroup preview shows the change without mutating the live stack");
    Check(stack.Find(groupId)->mask && stack.Find(groupId)->props.opacity == 0.5f,
        "Preview retains group mask and opacity");
    stack.Select(stack.At(stack.Children(groupId).back())->id);
    Check(compositor.Merge(*doc, false) && stack.Find(base) && stack.Children(groupId).size() == 1 &&
        compositor.ReadPixels(stack) == expected, "Merge sibling clipping pair without changing pixels");
    Check(doc->history.Undo(stack), "Undo merge down");
    Check(compositor.RasterizeGroup(*doc, groupId) && stack.Find(groupId)->image &&
        !stack.Find(groupId)->mask && stack.Children(groupId).empty() && compositor.ReadPixels(stack) == expected,
        "Rasterize group mask, opacity and clipping into exact pixels");
    Check(doc->history.Undo(stack), "Undo group rasterization");
    Check(compositor.Merge(*doc, true) && stack.Count() == 2 && stack.Find(hiddenId) && stack.Find(transparent) &&
        compositor.ReadPixels(stack) == expected, "Merge visible hierarchy and retain hidden top-level data");
    Check(doc->history.Undo(stack) && commands::Ungroup(*doc, groupId, true) &&
        compositor.ReadPixels(stack) == preview.pixels, "Confirmed ungroup matches its preview");
}

void TestGroupMergeGuardsGpu() {
    auto doc = Document::Create("Merge safety", 2, 1, {255, 255, 255, 128});
    auto& stack = doc->layers;
    LayerProperties groupProps{"Protected group"};
    groupProps.kind = LayerKind::Group;
    auto* group = stack.Insert(1, groupProps);
    const auto id = group->id;
    LayerProperties childProps{"Locked child"};
    childProps.parent = id;
    childProps.locked = true;
    auto* child = stack.Insert(2, childProps, {0, 0, 255, 128, 255, 0, 0, 255});
    stack.Select(id);
    commands::Commit(*doc, "Fixture");
    Compositor compositor;
    Check(compositor.Init(), "Initialize guard compositor");
    auto expected = compositor.ReadPixels(stack);
    const auto revision = doc->history.CurrentRevision();
    Check(PlanGroupRender(stack, GroupRenderAction::Rasterize, id).error == GroupOperationError::Locked &&
        !compositor.RasterizeGroup(*doc, id) && !compositor.Merge(*doc, true) &&
        !commands::Ungroup(*doc, id, true) &&
        compositor.ReadPixels(stack) == expected && doc->history.CurrentRevision() == revision,
        "Locked descendant blocks every destructive route without a pixel or history change");

    child->props.locked = false;
    child->props.visible = false;
    stack.Touch();
    expected = compositor.ReadPixels(stack);
    Check(PlanGroupRender(stack, GroupRenderAction::Rasterize, id).error == GroupOperationError::HiddenDescendants &&
        !compositor.RasterizeGroup(*doc, id) && !compositor.Merge(*doc, true) &&
        compositor.ReadPixels(stack) == expected && stack.Find(child->id)->image->Pixels()[2] == 255,
        "Hidden descendant remains editable and protected");

    child->props.visible = true;
    stack.Touch();
    LayerProperties overlay{"External clip"};
    overlay.clipped = true;
    const auto clipped = stack.Insert(stack.Count(), overlay, {200, 180, 50, 128, 50, 70, 90, 255})->id;
    stack.Select(id);
    expected = compositor.ReadPixels(stack);
    Check(!compositor.Merge(*doc, false) &&
        ValidateUngroup(stack, id, true) == GroupOperationError::ClippingBoundary &&
        compositor.ReadPixels(stack) == expected, "Prevent clipping chain reinterpretation across a merge or ungroup");
    Check(compositor.RasterizeGroup(*doc, id) && stack.Find(clipped)->props.clipped &&
        compositor.ReadPixels(stack) == expected, "Rasterization retains the external clipping base and exact appearance");
}

void TestGraphicsPreference() {
    Temp temp;
    const auto path = temp.path / "graphics-v1.txt";
    std::string error;
    Check(gfx::ReadPreference(path) == gfx::Backend::Auto, "Missing graphics settings use Auto");
    Check(gfx::StorePreference(path, gfx::Backend::Vulkan, error) &&
        gfx::ReadPreference(path) == gfx::Backend::Vulkan, "Persist an explicit renderer for next launch");
    Check(gfx::StorePreference(path, gfx::Backend::OpenGL, error) &&
        gfx::ReadPreference(path) == gfx::Backend::OpenGL, "Atomic replacement of renderer settings");
    Check(!gfx::ParseBackend("not-a-backend"), "Reject unknown renderer names");
    Check(!gfx::StorePreference(temp.path / "missing" / "graphics-v1.txt", gfx::Backend::Auto, error)
        && !error.empty() && gfx::ReadPreference(path) == gfx::Backend::OpenGL,
        "Failed write leaves the previous preference intact");
}

void TestCompositor() {
    Temp temp;
    auto doc = Document::Create("Orientation", 3, 2, {0, 0, 0, 0});
    auto& stack = doc->layers;
    auto* base = stack.Selected();
    base->image->Pixels() = {
        167, 9, 20, 255, 0, 0, 0, 0, 50, 50, 50, 255,
        5, 18, 210, 255, 0, 0, 0, 0, 50, 50, 50, 255};
    base->image->Changed({0, 0, 3, 2});
    commands::Commit(*doc, "Source");
    Compositor compositor;
    Check(compositor.Init(), "Compile GPU program");
    Check(compositor.ReadPixels(stack) == base->image->Pixels(), "GPU copy or row orientation");
    const auto file = temp.path / "export.png";
    Check(compositor.Export(stack, file), "Export PNG");
    Image image;
    Check(image.LoadFromFile(file.string()) && image.GetPixels()[0] == 167 && image.GetPixels()[12 + 2] == 210,
        "Export / reimport row orientation");

    auto* overlay = stack.Insert(1, {"Overlay"});
    overlay->props.x = 1;
    overlay->props.opacity = 0.5f;
    overlay->props.blend = BlendMode::Multiply;
    overlay->image->Pixels()[0] = 250;
    overlay->image->Pixels()[3] = 255;
    overlay->image->Changed({0, 0, 1, 1});
    commands::Commit(*doc, "Overlay");
    auto result = compositor.ReadPixels(stack);
    Check(result[0] == 167 && result[4] == 250 && result[7] >= 127 && result[7] <= 128, "Offset, alpha or blend over transparency");
    const auto hidden = stack.Insert(0, {"Hidden"})->id;
    stack.Selected()->props.visible = false;
    Check(commands::AddLayer(*doc, LayerKind::BrightnessContrast), "Add adjustment for GPU");
    auto* tone = stack.Selected();
    Check(commands::Reorder(*doc, tone->id, stack.Count() - 1), "Place adjustment on top");
    tone->props.brightness = 0.2f;
    doc->selection = {0, 0, 1, 1};
    Check(commands::AddMask(*doc), "Add adjustment mask");
    result = compositor.ReadPixels(stack);
    Check(result[0] > 167 && result[12] == 5 && result[7] <= 128, "Leaking mask or adjustment altered alpha");
    Check(compositor.Merge(*doc, true), "Merge visible");
    Check(stack.Count() == 2 && stack.Find(hidden) && !stack.Find(hidden)->props.visible, "Merge lost hidden layer");
    Check(result == compositor.ReadPixels(stack), "Merge visible changed composite");
    Check(doc->history.Undo(stack) && stack.Count() == 4, "Undo merge");
}

void TestAffineGpu() {
    auto doc = Document::Create("Affine GPU", 8, 6, {0, 0, 0, 0});
    auto& stack = doc->layers;
    auto& layer = *stack.Selected();
    auto& pixels = layer.image->Pixels();
    const auto pixel = [&](int x, int y) { return pixels.begin() + (y * 8 + x) * 4; };
    const std::array<unsigned char, 4> red{201, 1, 7, 255}, green{4, 202, 8, 255};
    std::copy(red.begin(), red.end(), pixel(1, 2));
    std::copy(green.begin(), green.end(), pixel(2, 2));
    layer.image->Changed({1, 2, 2, 1});
    Check(commands::AddMask(*doc), "Add transformed raster mask");
    layer.mask->Pixels()[2 * 8 + 2] = 0;
    layer.mask->Changed({2, 2, 1, 1});
    stack.Touch();
    const auto beforeRev = stack.Revision();
    const AffineTransform rotation{1, 1, 90, 0, 0};
    const LayerTransformPreview draft{layer.id, 5, 0, rotation};
    Compositor gpu;
    Check(gpu.Init() && gpu.Sample(stack, 1, 2) == red, "Initialize asymmetric transform source");
    Check(gpu.Render(stack, &draft) && stack.Revision() == beforeRev &&
        layer.props.affine == AffineTransform{} && gpu.Sample(stack, 1, 2) == red,
        "Preview cannot mutate or pollute the committed cache");
    Check(commands::SetLayerTransform(*doc, layer.id, 5, 0, rotation), "Rotate metadata with local pivot");
    Check(gpu.Sample(stack, 2, 1) == red &&
        gpu.Sample(stack, 2, 2) == std::array<unsigned char, 4>{}, "Rotate asymmetric pixels and source-local mask");
    stack.Select(layer.id);
    BrushEngine brush;
    BrushParams paint;
    paint.size = 1;
    paint.color = {0, 0, 1, 1};
    Check(commands::SetSelection(*doc, {2, 1, 1, 1}) &&
        brush.Begin(*doc, paint, 2.5f, 1.5f), "Paint in canvas coordinates through the inverse");
    brush.End();
    Check(gpu.Sample(stack, 2, 1) == std::array<unsigned char, 4>{0, 0, 255, 255} &&
        pixels[(2 * 8 + 2) * 4 + 1] == 202, "Mapped brush respects selection and adjacent source pixels");
    Check(commands::ClearSelectionPixels(*doc) && gpu.Sample(stack, 2, 1) == std::array<unsigned char, 4>{},
        "Clear visible selection through the inverse");
}

void TestCropGpu() {
    Temp temp;
    auto doc = Document::Create("Cropped export", 8, 6, {0, 0, 0, 255}, 300);
    auto& stack = doc->layers;
    auto& source = *stack.Selected()->image;
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 8; ++x) {
            auto* pixel = source.Pixels().data() + 4 * (y * 8 + x);
            pixel[0] = static_cast<unsigned char>(x * 20);
            pixel[1] = static_cast<unsigned char>(y * 30);
        }
    source.Changed(stack.SourceBounds());
    Compositor compositor;
    Check(compositor.Init() && commands::SetCanvasCrop(*doc, {2, 1, 4, 3}), "Initialize cropped compositor");
    const auto preview = compositor.ReadPreview(stack, 4);
    Check(preview.width == 4 && preview.height == 3 &&
        preview.pixels[0] == 40 && preview.pixels[1] == 30 &&
        preview.pixels[44] == 100 && preview.pixels[45] == 90, "Crop preview source origin and row order");
    const auto scaled = compositor.ReadPreview(stack, 2);
    Check(scaled.width == 2 && scaled.height == 1 && scaled.pixels[0] >= 40 && scaled.pixels[4] <= 100 &&
        scaled.pixels[1] >= 30 && scaled.pixels[1] <= 90, "Scaled preview reads only crop bounds");
    const auto path = temp.path / "crop.png";
    Image out;
    Check(compositor.Export(stack, path) && out.LoadFromFile(path.string()) &&
        out.GetWidth() == 4 && out.GetHeight() == 3 &&
        std::equal(preview.pixels.begin(), preview.pixels.end(), out.GetPixels()), "PNG export retains crop bounds and pixels");
    Check(commands::ResetCanvasCrop(*doc) && compositor.ReadPreview(stack, 8).pixels == source.Pixels(),
        "Reset restores original visible image");
}

void TestChannelToneProject() {
    Temp temp;
    auto doc = Document::Create("Channel tone", 3, 2, {64, 128, 192, 128});
    auto& stack = doc->layers;
    Check(commands::AddLayer(*doc, LayerKind::Curves), "Add channel curves");
    const auto id = stack.Selected()->id;
    auto curve = stack.Selected()->props;
    curve.curve = {{0, 0}, {0.5f, 0.75f}, {1, 1}};
    curve.channelCurves[0] = {{0, 1}, {1, 0}};
    Check(commands::UpdateLayer(*doc, id, curve, "Set channel curves"), "Update composite and red curves");
    auto invalid = curve;
    invalid.channelCurves[1] = {{0, 0}, {0.5f, 0.5f}, {0.5f, 0.4f}, {1, 1}};
    Check(!commands::UpdateLayer(*doc, id, invalid, "Invalid curve") && stack.Selected()->props == curve,
        "Reject duplicate X on green curve");
    Check(commands::AddLayer(*doc, LayerKind::HueSaturation), "Add Hue / Saturation");
    const auto hueId = stack.Selected()->id;
    Check(commands::SetTonePreset(*doc, hueId, "desaturate") && stack.Selected()->props.saturation == -1,
        "Apply Hue / Saturation preset");
    Check(doc->history.Undo(stack) && stack.Selected()->props.saturation == 0 &&
        doc->history.Redo(stack) && stack.Selected()->props.saturation == -1, "Preset is one undo step");
    auto hue = stack.Selected()->props;
    hue.hue = 120;
    hue.saturation = -0.25f;
    Check(commands::UpdateLayer(*doc, hueId, hue, "Hue"), "Set Hue / Saturation");
    invalid = hue;
    invalid.hue = 181;
    Check(!commands::UpdateLayer(*doc, hueId, invalid, "Invalid hue"), "Reject out of range hue");
    const auto path = temp.path / "channels.gsp";
    std::string error;
    Check(doc->SaveCopy(path, error), "Save v8 channel tone");
    std::ifstream version(path, std::ios::binary);
    version.seekg(8);
    Check(version.get() == 8, "Channel tone writes GSP v8");
    auto loaded = Document::Recover(path, error);
    Check(loaded && loaded->layers.At(1)->props == curve && loaded->layers.At(2)->props == hue,
        "Reopened channel curve and hue metadata");
    // Hue is the final adjustment; its float fields are followed only by the parent reference.
    version.close();
    std::fstream corrupt(path, std::ios::binary | std::ios::in | std::ios::out);
    corrupt.seekp(-12, std::ios::end);
    const char nan[] = {0, 0, static_cast<char>(0xc0), 0x7f};
    corrupt.write(nan, sizeof nan);
    corrupt.close();
    Check(!Document::Recover(path, error) && error.find("Invalid layer properties") != std::string::npos,
        "Reject corrupt non-finite hue data");
}

void TestChannelToneGpu() {
    auto doc = Document::Create("Channel tone GPU", 2, 2, {64, 128, 192, 128});
    auto& stack = doc->layers;
    Compositor compositor;
    Check(compositor.Init(), "Compile channel tone shader");
    Check(commands::AddLayer(*doc, LayerKind::Curves), "Add channel Curves GPU");
    auto curve = stack.Selected()->props;
    curve.curve = {{0, 0}, {0.5f, 0.75f}, {1, 1}};
    curve.channelCurves[0] = {{0, 1}, {1, 0}};
    Check(commands::UpdateLayer(*doc, stack.Selected()->id, curve, "Order"), "Edit RGB and red curve");
    const auto pixel = compositor.Sample(stack, 0, 0);
    Check(pixel && *pixel == std::array<unsigned char, 4>{159, 192, 224, 128},
        "Master before individual channel, preserve alpha");
    const auto histogram = compositor.HistogramRgb(stack);
    Check(histogram.red[159] == 4 && histogram.green[192] == 4 && histogram.blue[224] == 4,
        "Histogram bins independent");
    auto hueDoc = Document::Create("Hue GPU", 2, 2, {255, 0, 0, 96});
    auto& hueStack = hueDoc->layers;
    Check(commands::AddLayer(*hueDoc, LayerKind::HueSaturation), "Add Hue / Saturation GPU");
    auto hue = hueStack.Selected()->props;
    hue.hue = 120;
    Check(commands::UpdateLayer(*hueDoc, hueStack.Selected()->id, hue, "Rotate hue"), "Rotate hue +120");
    const auto rotated = compositor.Sample(hueStack, 0, 0);
    Check(rotated && *rotated == std::array<unsigned char, 4>{0, 255, 0, 96}, "Red rotates to green");
    Check(commands::SetTonePreset(*hueDoc, hueStack.Selected()->id, "desaturate"), "Desaturate");
    const auto gray = compositor.Sample(hueStack, 0, 0);
    Check(gray && (*gray)[0] == (*gray)[1] && (*gray)[1] == (*gray)[2] &&
        ((*gray)[0] == 127 || (*gray)[0] == 128) && (*gray)[3] == 96, "HSL saturation preserves lightness and alpha");
}

void TestToneGpu() {
    auto doc = Document::Create("Tone GPU", 128, 96, {64, 128, 192, 255}, 300);
    auto& stack = doc->layers;
    Compositor compositor;
    Check(compositor.Init(), "Compile new tone shader");
    Check(commands::AddLayer(*doc, LayerKind::Curves), "New Curves");
    auto curve = stack.Selected()->props;
    curve.curve = {{0, 0}, {0.5f, 0.75f}, {1, 1}};
    Check(commands::UpdateLayer(*doc, stack.Selected()->id, curve, "Curve"), "Set tone curve");
    Check(commands::SetSelection(*doc, {0, 0, 64, 96}) && commands::AddMask(*doc), "Mask Curves");
    auto changed = compositor.Sample(stack, 0, 0), unchanged = compositor.Sample(stack, 100, 0);
    Check(changed && unchanged && (*changed)[0] == 96 && (*unchanged)[0] == 64, "Curve should affect the masked half");
    Check(commands::AddLayer(*doc, LayerKind::BlackWhite), "New Black & White");
    auto mix = stack.Selected()->props;
    mix.mix = {1, 0, 0};
    Check(commands::UpdateLayer(*doc, stack.Selected()->id, mix, "Mixer"), "Set RGB mixer");
    changed = compositor.Sample(stack, 0, 0);
    Check(changed && *changed == std::array<unsigned char, 4>{96, 96, 96, 255}, "Grayscale weight");
    const auto histogram = compositor.Histogram(stack);
    Check(histogram[64] == 64 * 96 && histogram[96] == 64 * 96, "Histogram counts");
    const auto preview = compositor.ReadPreview(stack, 64);
    Check(preview.width == 64 && preview.height == 48 && preview.pixels[0] == 96, "Scaled GPU preview");
    Temp temp;
    const auto path = temp.path / "print.png";
    Check(compositor.Export(stack, path), "Export print PNG");
    std::ifstream png(path, std::ios::binary);
    png.seekg(37);
    std::array<unsigned char, 8> header{};
    png.read(reinterpret_cast<char*>(header.data()), header.size());
    Check(header == std::array<unsigned char, 8>{'p', 'H', 'Y', 's', 0, 0, 46, 35}, "PNG 300 PPI");
}

#ifdef GRAPHITE_LIVE_AGENT
void TestLiveAgent() {
    using namespace std::chrono_literals;
    Temp temp;
    const auto path = temp.path / "session";
    auto doc = Document::Create("Live", 16, 16, {150, 150, 150, 255});
    Compositor compositor;
    Check(compositor.Init(), "Initialize live test GPU");
    agent::LiveSession live(path);
    agent::LiveTransport client(path, false);
    const auto tick = [&] { live.Tick(doc.get(), 1, compositor, true, true); };
    const auto ask = [&](const std::string& name, const agent::Json& args) {
        auto response = std::async(std::launch::async, [&] { return client.Call(name, args); });
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (response.wait_for(5ms) != std::future_status::ready && std::chrono::steady_clock::now() < deadline) tick();
        return response.get();
    };
    const auto submit = [&] {
        const auto revision = ask("inspect_document", agent::Json::object()).data.at("revision");
        return agent::Json{{"document_id", 1}, {"expected_revision", revision}, {"label", "Live test"},
            {"operations", agent::Json::array({{{"op", "layer.add"}, {"kind", "curves"}}})}};
    };
    const auto contract = ask("get_editor_contract", agent::Json::object()).data;
    Check(contract.at("schema_version") == 1 && contract.at("mode") == "live" &&
        contract.at("mutation").at("requires_desktop_approval") == true, "Discover live approval contract");
    auto args = submit();
    bool refused = false;
    try { ask("edit_document", args); } catch (const agent::ProtocolError& error) {
        refused = error.Code() == "unsupported_tool";
    }
    Check(refused && doc->layers.Count() == 1, "A client must not bypass review");
    auto first = ask("propose_edit", args).data;
    Check(live.Pending() && doc->layers.Count() == 1, "Pending proposal should preserve live layers");
    commands::SetSelection(*doc, {0, 0, 5, 5});
    tick();
    Check(live.Pending()->stale, "Selection change should stale the proposal");
    live.Decide(true);
    tick();
    Check(ask("proposal_status", {{"proposal_id", first["proposal_id"]}}).data["status"] == "stale" &&
        doc->layers.Count() == 1, "Stale proposal must not apply");
    auto fresh = ask("propose_edit", submit()).data;
    live.Decide(true);
    tick();
    Check(ask("proposal_status", {{"proposal_id", fresh["proposal_id"]}}).data["status"] == "applied", "Apply live proposal");
    Check(doc->layers.Count() == 2 && doc->history.Entries().size() == 2 && doc->history.Undo(doc->layers) &&
        doc->layers.Count() == 1, "Live edit undo");
    auto decline = ask("propose_edit", submit()).data;
    live.Decide(false);
    tick();
    Check(ask("proposal_status", {{"proposal_id", decline["proposal_id"]}}).data["status"] == "declined" &&
        doc->layers.Count() == 1, "Decline restores unchanged document");

    auto crop = submit();
    crop["operations"] = agent::Json::array({
        {{"op", "document.crop_canvas"}, {"x", 3}, {"y", 2}, {"width", 10}, {"height", 5}}
    });
    const auto cropProposal = ask("propose_edit", crop).data;
    const auto* review = live.Pending();
    Check(review && review->before.texture && review->after.texture && review->before.width == 16 &&
        review->before.height == 16 && review->after.width == 10 && review->after.height == 5 &&
        doc->layers.CanvasBounds() == Rect{0, 0, 16, 16}, "Live crop preview preserves both aspects and is non-mutating");
    live.Decide(true);
    tick();
    Check(ask("proposal_status", {{"proposal_id", cropProposal["proposal_id"]}}).data["status"] == "applied" &&
        doc->layers.CanvasBounds() == Rect{3, 2, 10, 5} && doc->history.Undo(doc->layers) &&
        doc->layers.CanvasBounds() == Rect{0, 0, 16, 16}, "Live crop approves and reverts with one undo");
}
#endif

void TestTiledCompositor(const std::filesystem::path& signature = {}) {
    constexpr int width = 67, height = 45, edge = 16;
    auto doc = Document::Create("Tile parity", width, height, {27, 36, 62, 182});
    auto& stack = doc->layers;
    const auto independent = [&](int seed, bool mask = false) {
        Bytes pixels(width * height * (mask ? 1 : 4));
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                auto* p = pixels.data() + (y * width + x) * (mask ? 1 : 4);
                p[0] = (x * 17 + y * 29 + seed * 19) % 256;
                if (!mask) {
                    p[1] = (x * 5 + y * 7 + seed * 11) % 256;
                    p[2] = (x * 13 + y * 3 + seed * 23) % 256;
                    p[3] = (x * 11 + y * 17 + seed * 31) % 256;
                }
            }
        return pixels;
    };
    LayerProperties rootGroup{"Outer"};
    rootGroup.kind = LayerKind::Group;
    rootGroup.blend = BlendMode::Multiply;
    rootGroup.opacity = .7f;
    const auto outer = stack.Insert(stack.Count(), rootGroup, {}, independent(1, true))->id;
    LayerProperties innerGroup{"Inner"};
    innerGroup.kind = LayerKind::Group;
    innerGroup.parent = outer;
    innerGroup.opacity = .65f;
    const auto inner = stack.Insert(stack.Count(), innerGroup, {}, independent(2, true))->id;
    LayerProperties base{"Affine base"};
    base.parent = inner;
    base.x = -7;
    base.y = 9;
    base.affine = {-1.25f, .75f, 33.0f, 44.0f, 22.0f};
    const auto baseId = stack.Insert(stack.Count(), base, independent(3), independent(4, true))->id;
    LayerProperties clipped{"Clipped paint"};
    clipped.parent = inner;
    clipped.clipped = true;
    clipped.blend = BlendMode::Screen;
    clipped.x = 7;
    stack.Insert(stack.Count(), clipped, independent(5));
    LayerProperties tone{"Clipped tone outside inner group"};
    tone.parent = outer;
    tone.clipped = true;
    tone.kind = LayerKind::BrightnessContrast;
    tone.brightness = .1f;
    stack.Insert(stack.Count(), tone, {}, independent(6, true));
    commands::Commit(*doc, "Tile fixture");

    Compositor reference(Compositor::DefaultScratchLimit, Document::MaxDimension);
    Compositor tiled(Compositor::DefaultScratchLimit, edge);
    Check(reference.Init() && tiled.Init(), "Initialize one-tile reference and tiled compositor");
    const auto expected = reference.ReadPixels(stack);
    if (!signature.empty()) {
        Check(!expected.empty(), "Render cross-backend fixture");
        std::ofstream out(signature, std::ios::binary);
        out.write(reinterpret_cast<const char*>(expected.data()), static_cast<std::streamsize>(expected.size()));
        out.close();
        Check(bool(out), "Write cross-backend fixture pixels");
        return;
    }
    Check(!expected.empty() && tiled.ReadPixels(stack) == expected, "Nested masks/clipping/offset/affine parity across edge tiles");

    constexpr auto fullBytes = std::size_t(width) * height * 4;
    constexpr auto maxTiled = fullBytes + std::size_t(edge) * edge * 8 * (LayerStack::MaxGroupDepth * 2 + 3);
    Check(tiled.ScratchBytes() <= maxTiled && tiled.ScratchBytes() < reference.ScratchBytes(),
        "Large path bounds depth buffers to the tile while retaining one full output");

    const LayerTransformPreview draft{baseId, 23, -11, {.8f, -1.21f, -33.0f, 30.0f, 16.0f}};
    const auto readDraft = [&](Compositor& compositor) {
        const auto texture = compositor.Render(stack, &draft);
        Check(bool(texture), "Render non-destructive tiled affine preview");
        return compositor.ReadRendered(texture, width, height);
    };
    const auto expectedDraft = readDraft(reference);
    Check(expectedDraft != expected && readDraft(tiled) == expectedDraft, "Pending affine preview remains seam-free");
    Check(commands::SetCanvasCrop(*doc, {13, 7, 43, 35}), "Fixture crop spans irregular tile edges");
    const auto cropped = reference.ReadPreview(stack, 100);
    const auto tilesCrop = tiled.ReadPreview(stack, 100);
    Check(cropped.width == 43 && cropped.height == 35 && tilesCrop.pixels == cropped.pixels,
        "Cropped tile assembly preserves source offsets and row order");
    const auto referenceSmall = reference.ReadPreview(stack, 23, PreviewFilter::Linear);
    const auto tiledSmall = tiled.ReadPreview(stack, 23, PreviewFilter::Linear);
    Check(tiledSmall.width == referenceSmall.width && tiledSmall.height == referenceSmall.height &&
        tiledSmall.pixels == referenceSmall.pixels, "Linear downscale is byte-identical from stitched output");
    Check(tiled.BeginAsyncPreview(stack, 100), "Queue cropped stitched readback");
    gfx::Frame();
    const auto pbo = tiled.PollAsyncPreview();
    Check(pbo && pbo->pixels == cropped.pixels, "Stitched output supports asynchronous readback");

    stack.Select(stack.At(stack.Children(inner).back())->id);
    Check(reference.Merge(*doc, false), "Reference isolated sibling merge");
    const auto referenceMerge = reference.ReadPixels(stack);
    Check(doc->history.Undo(stack) && tiled.Merge(*doc, false) && tiled.ReadPixels(stack) == referenceMerge,
        "Isolated sibling merge reads exact pixels from stitched tiles");
    Check(doc->history.Undo(stack) && reference.RasterizeGroup(*doc, outer), "Reference isolated group raster");
    const auto referenceRaster = reference.ReadPixels(stack);
    Check(doc->history.Undo(stack) && tiled.RasterizeGroup(*doc, outer) && tiled.ReadPixels(stack) == referenceRaster,
        "Group rasterization reads exact pixels and keeps exterior blend");
}

void TestProductionTileBudget() {
    constexpr int width = 1025, height = 769;
    constexpr std::size_t budget = 11U * 1024 * 1024;
    constexpr std::array<unsigned char, 4> pixel{37, 129, 57, 168};
    auto doc = Document::Create("Production tile bounds", width, height, pixel);
    Check(commands::GroupSelection(*doc) && commands::GroupSelection(*doc),
        "Two nested groups create three simultaneous compositing depths");
    Compositor boundedTiles(budget);
    Compositor boundedReference(budget, Document::MaxDimension);
    Check(boundedTiles.Init() && boundedReference.Init(), "Initialize production and reference memory fixtures");
    Check(boundedTiles.Sample(doc->layers, 512, 512) == pixel &&
        boundedTiles.Sample(doc->layers, width - 1, height - 1) == pixel,
        "Production default assembles both interior and last one-column tiles under budget");
    Check(!boundedReference.Render(doc->layers) && !boundedReference.Error().empty(),
        "Reference whole-surface composer rejects the same deep document under the same budget");
    constexpr std::size_t stitched = std::size_t(width) * height * 4;
    constexpr std::size_t tilePair = std::size_t(Compositor::DefaultTileEdge) * Compositor::DefaultTileEdge * 8;
    Check(boundedTiles.ScratchBytes() == stitched + 3 * tilePair && boundedTiles.ScratchBytes() <= budget,
        "Production scratch equals one full texture and the active three tile pairs");

    auto flat = Document::Create("Same-size flatter document", width, height, pixel);
    Check(boundedTiles.Render(flat->layers) && boundedTiles.ScratchBytes() == stitched + tilePair,
        "Unused same-size depth buffers are released on successful recomposition");
}

void TestIndependentRasterUploads() {
    const std::array<unsigned char, 4> pixel{37, 85, 201, 255};
    auto doc = Document::Create("Shared raster revisions", 8, 8, pixel);
    auto& raster = *doc->layers.At(0)->image;
    const auto snapshot = raster.Capture();
    Compositor editor, worker;
    Check(editor.Init() && worker.Init(), "Initialize two independent texture caches");
    Check(editor.Sample(doc->layers, 0, 0) == pixel && worker.Sample(doc->layers, 0, 0) == pixel,
        "Both caches start from the same document pixels");
    raster.Pixels()[0] = 113;
    raster.Changed({0, 0, 1, 1});
    doc->layers.Touch();
    auto stroke = pixel;
    stroke[0] = 113;
    Check(editor.Sample(doc->layers, 0, 0) == stroke && worker.Sample(doc->layers, 0, 0) == stroke,
        "One consumer must not clear another consumer's pending texture changes");
    for (int i = 0; i < 40; ++i) {
        raster.Pixels()[0] = static_cast<unsigned char>(i + 20);
        raster.Changed({0, 0, 1, 1});
    }
    doc->layers.Touch();
    auto edited = pixel;
    edited[0] = 59;
    Check(worker.Sample(doc->layers, 0, 0) == edited, "A lagging cache refreshes its entire texture");
    raster.Restore(snapshot);
    doc->layers.Touch();
    Check(editor.Sample(doc->layers, 0, 0) == pixel && worker.Sample(doc->layers, 0, 0) == pixel,
        "Restoring an undo snapshot invalidates both renderer caches");
}

void TestCompositorScratchBudget() {
    const std::array<unsigned char, 4> color{22, 99, 180, 255};
    auto grouped = Document::Create("Budget group", 16, 16, color);
    Check(commands::GroupSelection(*grouped), "Create budget fixture group");
    const auto revision = grouped->history.CurrentRevision();
    const auto range = grouped->layers.Capture();
    Compositor bounded(16 * 16 * 8);
    Check(bounded.Init(), "Initialize bounded compositor");
    Check(!bounded.Render(grouped->layers) && !bounded.Error().empty(), "Reject over-budget group");
    Check(grouped->history.CurrentRevision() == revision && grouped->layers.Capture().layers == range.layers,
        "Budget failure must not mutate layer data or history");
    auto flat = Document::Create("Budget flat", 8, 8, color);
    Check(bool(bounded.Render(flat->layers)) && bounded.Error().empty(), "Obsolete scratch must be reclaimed");
    Check(bounded.ScratchBytes() == 8 * 8 * 8, "Count root ping-pong allocation");
    const auto preview = bounded.ReadPreview(flat->layers, 4);
    Check(preview.width == 4 && preview.pixels[0] == color[0] &&
        bounded.ScratchBytes() == 8 * 8 * 8 + 4 * 4 * 4, "Bound and account for scaled preview");
}

void TestAsyncCompositePreview() {
    auto doc = Document::Create("Async preview", 16, 12, {27, 98, 177, 255});
    Check(commands::SetCanvasCrop(*doc, {3, 2, 8, 4}), "Crop preview fixture");
    Compositor compositor(8192);
    Check(compositor.Init(), "Initialize async preview compositor");
    const auto synchronous = compositor.ReadPreview(doc->layers, 4);
    const auto start = std::chrono::steady_clock::now();
    Check(compositor.BeginAsyncPreview(doc->layers, 4) && compositor.AsyncPreviewPending(),
        "Queue cropped scale readback");
    const auto queued = std::chrono::steady_clock::now();
    Check(!compositor.BeginAsyncPreview(doc->layers, 4), "One BGFX preview in flight");
    gfx::Frame();
    auto result = compositor.PollAsyncPreview();
    const auto finished = std::chrono::steady_clock::now();
    Check(result && result->width == synchronous.width && result->height == synchronous.height &&
        result->pixels == synchronous.pixels, "Async previews match synchronous cropped scaling");
    Check(!compositor.AsyncPreviewPending(), "Staging texture released after readback");
    Check(compositor.BeginAsyncPreview(doc->layers, 12), "Queue natural-size readback");
    compositor.CancelAsyncPreview();
    gfx::Frame();
    Check(!compositor.PollAsyncPreview() && !compositor.AsyncPreviewPending(), "Discard pending data safely");
    std::cout << "Async preview queue "
        << std::chrono::duration_cast<std::chrono::microseconds>(queued - start).count() << " us, total "
        << std::chrono::duration_cast<std::chrono::microseconds>(finished - start).count() << " us\n";
}

void MeasureCompositeTiles() {
    constexpr std::array<unsigned char, 4> color{28, 106, 193, 255};
    constexpr std::array sizes{std::pair{3840, 2160}, std::pair{7680, 4320}};
    std::cout << "Renderer: " << gfx::ActiveBackend() << '\n';
    for (const auto [width, height] : sizes) {
        auto doc = Document::Create("Tile scaling probe", width, height, color);
        Check(doc && commands::GroupSelection(*doc) && commands::GroupSelection(*doc), "Create UHD tile fixture");
        Compositor tiled;
        Check(tiled.Init(), "Create UHD tile compositor");
        const auto start = std::chrono::steady_clock::now();
        Check(bool(tiled.Render(doc->layers)), "Render UHD fixture");
        gfx::Frame();
        const auto done = std::chrono::steady_clock::now();
        Check(tiled.Sample(doc->layers, width - 1, height - 1) == color, "UHD last pixel");
        std::cout << width << 'x' << height << " scratch_bytes=" << tiled.ScratchBytes()
            << " first_render_including_source_upload_ms="
            << std::chrono::duration_cast<std::chrono::milliseconds>(done - start).count() << '\n';
    }
}

int GpuTests(bool measureTiles = false, const std::filesystem::path& signature = {}) {
#if defined(__linux__)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
    if (!glfwInit()) return 77;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    auto* window = glfwCreateWindow(32, 32, "Graphite BGFX tests", nullptr, nullptr);
    struct GLFWCleanup {
        GLFWwindow* window;
        ~GLFWCleanup() { if (window) glfwDestroyWindow(window); glfwTerminate(); }
    } cleanup{window};
    gfx::Device device;
    if (!window || !device.Open(window, gfx::RequestedBackend())) {
        std::cerr << "Could not open requested BGFX test device.\n";
        return 77;
    }
    std::cout << "BGFX backend: " << gfx::ActiveBackend() << '\n';
    if (!signature.empty()) {
        TestTiledCompositor(signature);
        return 0;
    }
    if (measureTiles) {
        MeasureCompositeTiles();
        return 0;
    }
    TestCompositor();
    TestGroupMergeGpu();
    TestGroupMergeGuardsGpu();
    TestIndependentRasterUploads();
    TestCompositorScratchBudget();
    TestTiledCompositor();
    TestProductionTileBudget();
    TestAsyncCompositePreview();
    TestCropGpu();
    TestAffineGpu();
    TestToneGpu();
    TestChannelToneGpu();
    TestClippingGpu();
    TestGroupCloneGpu();
#ifdef GRAPHITE_LIVE_AGENT
    TestLiveAgent();
#endif
    return 0;
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--gpu-parity") return GpuTests(false, argv[2]);
        if (argc > 1 && std::string_view(argv[1]) == "--gpu") return GpuTests();
        if (argc > 1 && std::string_view(argv[1]) == "--tile-metrics") return GpuTests(true);
        TestGraphicsPreference();
        TestCanvasCrop();
        TestSelectionComposition();
        TestSnapshotTransfer();
        TestAffineTransform();
        TestHistory();
        TestBrushDynamics();
        TestProject();
        TestLayerOrganization();
        TestPopulatedGroupLifecycle();
        TestLayerTreeGuards();
        TestBatch();
        TestSelectionAndRecovery();
        TestChannelToneProject();
        TestCoverage();
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
