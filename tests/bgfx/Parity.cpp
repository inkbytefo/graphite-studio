#include "Fixture.h"
#include "core/Compositor.h"
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

parity::Fixture MakeFixture(std::string_view name) {
    parity::Fixture f;
    const unsigned count = unsigned(f.width) * f.height;
    for (unsigned i = 0; i < count; ++i) {
        const auto b = static_cast<unsigned char>(i * 7);
        f.below.insert(f.below.end(), {b, static_cast<unsigned char>(255 - b),
            static_cast<unsigned char>(19 + i * 3), static_cast<unsigned char>(i % 3 == 0 ? 0 : i % 3 == 1 ? 125 : 255)});
        f.above.insert(f.above.end(), {static_cast<unsigned char>(252 - b),
            static_cast<unsigned char>(18 + i * 5), b, static_cast<unsigned char>(i % 4 == 0 ? 0 : i % 4 == 1 ? 101 : 255)});
    }
    if (name == "orientation") {
        std::fill(f.below.begin(), f.below.end(), 0);
        for (unsigned p = 3; p < f.above.size(); p += 4) f.above[p] = 255;
    } else if (name == "masked-offset-multiply") {
        f.opacity = .625f;
        f.multiply = true;
        f.x = 2;
        f.y = -1;
        for (unsigned i = 0; i < count; ++i) f.mask.push_back(static_cast<unsigned char>((i * 43) & 255));
    } else if (name != "straight-alpha") {
        throw std::runtime_error("Unknown fixture");
    }
    return f;
}

struct Glfw {
    Glfw() {
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
        if (!glfwInit()) throw std::runtime_error("X11/GLFW initialization failed");
    }
    ~Glfw() { glfwTerminate(); }
};

core::Bytes RenderLegacy(const parity::Fixture& f) {
    auto doc = core::Document::Create("BGFX parity", f.width, f.height, {0, 0, 0, 0});
    auto& stack = doc->layers;
    auto* bottom = stack.Selected();
    bottom->image->Pixels() = f.below;
    bottom->image->Changed({0, 0, f.width, f.height});
    auto* top = stack.Insert(1, {"Top"});
    top->image->Pixels() = f.above;
    top->image->Changed({0, 0, f.width, f.height});
    top->props.opacity = f.opacity;
    top->props.blend = f.multiply ? core::BlendMode::Multiply : core::BlendMode::Normal;
    top->props.x = f.x;
    top->props.y = f.y;
    if (!f.mask.empty()) top->mask = std::make_unique<core::Raster>(f.width, f.height, 1, f.mask);
    core::Compositor compositor;
    if (!compositor.Init()) throw std::runtime_error("Existing Graphite compositor initialization failed");
    return compositor.ReadPixels(stack);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 5) throw std::runtime_error("Usage: graphite-bgfx-parity legacy|opengl|vulkan fixture shaders output");
        const std::string_view backend = argv[1];
        if (backend != "legacy" && backend != "opengl" && backend != "vulkan")
            throw std::runtime_error("Unknown renderer");
        const auto fixture = MakeFixture(argv[2]);
        Glfw glfw;
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        if (backend == "legacy") {
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        } else {
            glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        }
        auto* window = glfwCreateWindow(64, 64, "Graphite BGFX parity", nullptr, nullptr);
        if (!window) throw std::runtime_error("Fixture window creation failed");
        core::Bytes pixels;
        if (backend == "legacy") {
            glfwMakeContextCurrent(window);
            if (!gladLoadGL(glfwGetProcAddress)) throw std::runtime_error("Unable to load OpenGL 4.5");
            pixels = RenderLegacy(fixture);
        } else {
            pixels = parity::RenderBgfx(fixture, backend == "vulkan", argv[3], glfwGetX11Display(),
                reinterpret_cast<void*>(static_cast<std::uintptr_t>(glfwGetX11Window(window))));
        }
        if (pixels.size() != std::size_t(fixture.width) * fixture.height * 4)
            throw std::runtime_error("Readback did not return a complete RGBA8 frame");
        std::ofstream file(argv[4], std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
        file.close();
        if (!file) throw std::runtime_error("Failed to write fixture output");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
