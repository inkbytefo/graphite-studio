#include "core/DocumentCommands.h"
#include "core/Gradient.h"
#include "core/RasterPaint.h"
#include "gfx/Device.h"
#include "render2d/Compositor.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
void Check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void RequireExact(const core::Bytes& a, const core::Bytes& b, const char* memory) {
    Check(a.size() == b.size(), "inconsistent readback sizes");
    const auto [difference, _] = std::mismatch(a.begin(), a.end(), b.begin());
    if (difference != a.end()) {
        std::cerr << memory << "; first differing channel at byte " << (difference - a.begin()) << '\n';
        throw std::runtime_error(memory);
    }
}

void Test(int width, int height, int previewTile) {
    using namespace core;
    using namespace core::commands;
    auto doc = Document::Create("Three layers", width, height, {236, 230, 205, 255});
    Check(bool(doc), "create multilayer fixture");
    Check(SetSelection(*doc, {0, 0, width, height}), "select source");
    Check(AddLayer(*doc, LayerKind::Raster, "Midground") && FillSelection(*doc, {.09f, .29f, .49f, .85f}),
          "paint midground");
    Check(AddLayer(*doc, LayerKind::Raster, "Warm glaze") && FillSelection(*doc, {.91f, .65f, .22f, .90f}),
          "paint top glaze");
    Check(SetSelection(*doc, {}) && AddMask(*doc), "add mask");
    Check(SelectEllipse(*doc, {width / 7, height / 6, 5 * width / 7, 4 * height / 6}),
          "prepare an antialiased selection");
    const auto& layer = *doc->layers.Selected();
    const auto beforeMask = layer.mask->Capture();
    const auto before = doc->history.CurrentRevision();

    // Clone only the destined mask. The renderer must blend it with the untouched original stack.
    auto stage = Document::Create("Mask only", 1, 1, {0, 0, 0, 0});
    stage->layers = LayerStack(width, height);
    stage->history = {};
    stage->history.Suspend();
    LayerStackSnapshot snapshot;
    snapshot.selected = layer.id;
    snapshot.editMask = true;
    snapshot.layers.push_back({layer.id, layer.props, {}, beforeMask});
    stage->layers.Restore(snapshot);
    stage->selection = doc->selection;
    stage->selectionPixels = doc->selectionPixels;
    const Gradient g{GradientKind::Radial, width * .35f, height * .40f, width * .75f, height * .72f,
                     {0, 0, 0, .85f}, {1, 1, 1, .55f}};

    render2d::Compositor live;
    render2d::Compositor preview(96u * 1024 * 1024, previewTile);
    Check(live.Init() && preview.Init(), "initialize BGFX");
    const auto original = live.ReadPixels(doc->layers);
    Check(original.size() == std::size_t(width) * height * 4, "original BGFX output");

    const auto started = std::chrono::steady_clock::now();
    Check(ApplyGradient(*stage, g), "stage radial mask gradient");
    const auto& draftMask = *stage->layers.Selected()->mask;
    Check(!preview.RenderRasterPreview(doc->layers, layer.id, false, draftMask, live.SourceTextures()),
          "reject mismatched override channel count");
    const auto result = preview.RenderRasterPreview(doc->layers, layer.id, true, draftMask, live.SourceTextures());
    Check(bool(result), "render staged mask");
    const auto draft = preview.ReadRendered(result, width, height);
    const auto milliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - started).count();

    Check(draft.size() == original.size() && draft != original, "must draw real draft pixels");
    Check(layer.mask->Capture() == beforeMask && doc->history.CurrentRevision() == before,
          "draft must not mutate source mask or undo");
    const auto unmodified = live.ReadPixels(doc->layers);
    RequireExact(original, unmodified, "separate live render was altered before Apply");

    Check(ApplyGradient(*doc, g), "apply radial mask gradient");
    const auto applied = live.ReadPixels(doc->layers);
    RequireExact(draft, applied, "full draft and Apply pixel mismatch");
    std::cout << gfx::ActiveBackend() << " " << width << 'x' << height << ", " << draft.size()
              << " RGBA8 bytes: draft == Apply; source unchanged during draft; draft+readback "
              << milliseconds << " ms\n";
}
} // namespace

int main(int argc, char** argv) {
    if (!glfwInit()) return 77;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    auto* window = glfwCreateWindow(64, 64, "Paint preview parity", nullptr, nullptr);
    int result = 77;
    if (window) {
        try {
            gfx::Device device;
            if (device.Open(window, gfx::RequestedBackend())) {
                const bool full = argc == 2 && std::string_view(argv[1]) == "--4k";
                Test(full ? 3840 : 960, full ? 2160 : 540, full ? 1024 : 512);
                result = 0;
            }
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            result = 1;
        }
        glfwDestroyWindow(window);
    }
    glfwTerminate();
    return result;
}
