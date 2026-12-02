#include "core/BrushEngine.h"
#include "core/Compositor.h"
#include "core/DocumentCommands.h"
#include "core/Image.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace core;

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
    Check(glGetError() == GL_NO_ERROR, "Compositor GL state error");
    Check(compositor.Merge(*doc, true), "Merge visible");
    Check(stack.Count() == 2 && stack.Find(hidden) && !stack.Find(hidden)->props.visible, "Merge lost hidden layer");
    Check(result == compositor.ReadPixels(stack), "Merge visible changed composite");
    Check(doc->history.Undo(stack) && stack.Count() == 4, "Undo merge");
}

int GpuTests() {
    if (!glfwInit()) {
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
        if (!glfwInit()) return 77;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    if (glfwGetPlatform() == GLFW_PLATFORM_NULL)
        glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
    auto* window = glfwCreateWindow(32, 32, "Graphite GPU tests", nullptr, nullptr);
    if (!window) {
        const char* error = nullptr;
        glfwGetError(&error);
        std::cerr << "OpenGL context unavailable: " << (error ? error : "unknown") << '\n';
        glfwTerminate();
        return 77;
    }
    glfwMakeContextCurrent(window);
    struct GLFWCleanup {
        GLFWwindow* window;
        ~GLFWCleanup() { glfwDestroyWindow(window); glfwTerminate(); }
    } cleanup{window};
    Check(gladLoadGL(glfwGetProcAddress) != 0, "Load OpenGL");
    TestCompositor();
    return 0;
}
}

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::string_view(argv[1]) == "--gpu") return GpuTests();
        TestHistory();
        TestProject();
        TestBatch();
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
