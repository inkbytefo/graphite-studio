#include "gfx/Device.h"
#include "gfx/Preferences.h"
#include "GraphiteShaders.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define GLFW_EXPOSE_NATIVE_WIN32
#elif defined(__APPLE__)
#define GLFW_EXPOSE_NATIVE_COCOA
#else
#define GLFW_EXPOSE_NATIVE_X11
#endif
#include <GLFW/glfw3native.h>

namespace gfx {
namespace {
using Renderer = bgfx::RendererType;
bool opened = false;
bgfx::ViewId next = 0;
std::uint32_t frame = 0;
Renderer::Enum Type(Backend backend) {
    switch (backend) {
    case Backend::Vulkan: return Renderer::Vulkan;
    case Backend::OpenGL: return Renderer::OpenGL;
    case Backend::Direct3D12: return Renderer::Direct3D12;
    case Backend::Metal: return Renderer::Metal;
    default: return Renderer::Count;
    }
}
constexpr auto Candidates = std::array{
#if defined(__APPLE__)
    Backend::Metal
#elif defined(_WIN32)
    Backend::Direct3D12, Backend::Vulkan, Backend::OpenGL
#else
    Backend::Vulkan, Backend::OpenGL
#endif
};
}

std::span<const Backend> AvailableBackends() { return Candidates; }

std::string_view BackendKey(Backend backend) {
    switch (backend) {
    case Backend::Vulkan: return "vulkan";
    case Backend::OpenGL: return "opengl";
    case Backend::Direct3D12: return "d3d12";
    case Backend::Metal: return "metal";
    default: return "auto";
    }
}

std::string_view BackendLabel(Backend backend) {
    switch (backend) {
    case Backend::Vulkan: return "Vulkan";
    case Backend::OpenGL: return "OpenGL";
    case Backend::Direct3D12: return "Direct3D 12";
    case Backend::Metal: return "Metal";
    default: return "Auto";
    }
}

std::optional<Backend> ParseBackend(std::string_view key) {
    for (const auto backend : {Backend::Auto, Backend::Vulkan, Backend::OpenGL, Backend::Direct3D12, Backend::Metal})
        if (BackendKey(backend) == key) return backend;
    return {};
}

Backend RequestedBackend() {
    const auto* value = std::getenv("GRAPHITE_BACKEND");
    if (!value) return Backend::Auto;
    if (const auto result = ParseBackend(value)) return *result;
    throw std::invalid_argument("GRAPHITE_BACKEND must be auto, vulkan, opengl, d3d12 or metal");
}
Device::~Device() { Shutdown(); }

bool Device::Open(GLFWwindow* window, Backend request) {
    if (opened) return false;
    bgfx::Init init;
    init.fallback = false;
    init.swapChain.width = init.swapChain.height = 0;
    if (window) {
        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        init.swapChain.width = std::max(w, 1);
        init.swapChain.height = std::max(h, 1);
        init.swapChain.flags = BGFX_RESET_VSYNC;
#if defined(_WIN32)
        init.swapChain.nwh = glfwGetWin32Window(window);
#elif defined(__APPLE__)
        init.swapChain.nwh = glfwGetCocoaWindow(window);
#else
        if (glfwGetPlatform() != GLFW_PLATFORM_X11) return false;
        init.swapChain.ndt = glfwGetX11Display();
        init.swapChain.nwh = reinterpret_cast<void*>(static_cast<std::uintptr_t>(glfwGetX11Window(window)));
#endif
    }
    const auto tryBackend = [&](Backend backend) {
        if (std::find(Candidates.begin(), Candidates.end(), backend) == Candidates.end()) return false;
        init.type = Type(backend);
        bgfx::renderFrame(); // this owner thread also submits/presents graphics
        if (!bgfx::init(init)) return false;
        if (bgfx::getRendererType() != init.type) { bgfx::shutdown(); return false; }
        m_Opened = opened = true;
        next = 0;
        frame = 0;
        return true;
    };
    if (request != Backend::Auto) return tryBackend(request);
    for (const auto backend : Candidates)
        if (tryBackend(backend)) return true;
    return false;
}

void Device::Shutdown() {
    if (m_Opened) {
        bgfx::shutdown();
        m_Opened = opened = false;
    }
}

bool Ready() { return opened; }
std::string_view ActiveBackend() { return opened ? bgfx::getRendererName(bgfx::getRendererType()) : "inactive"; }
bgfx::ViewId PresentView() { return NextView(); }
bgfx::ViewId NextView() {
    if (next >= bgfx::getCaps()->limits.maxViews - 1) Frame();
    const auto view = next++;
    bgfx::resetView(view);
    return view;
}
std::uint32_t Frame() {
    if (opened) {
        frame = bgfx::frame();
        next = 0;
    }
    return frame;
}
std::uint32_t LastFrame() { return frame; }
void Drain(std::uint32_t target) {
    if (target == UINT32_MAX || !opened) return;
    while (LastFrame() < target) Frame();
}
void Resize(int w, int h) {
    if (!opened || w <= 0 || h <= 0) return;
    bgfx::SwapChain swap;
    swap.width = w;
    swap.height = h;
    swap.flags = BGFX_RESET_VSYNC;
    bgfx::reset(BGFX_RESET_NONE, &swap);
}

bgfx::ProgramHandle Program(std::string_view name) {
    const auto type = bgfx::getRendererType();
    const std::string_view backend = type == Renderer::OpenGL ? "glsl" :
        type == Renderer::Vulkan ? "spirv" : type == Renderer::Direct3D12 ? "dxil" : "metal";
    const auto load = [&](std::string_view stage) -> bgfx::ShaderHandle {
        for (const auto& shader : EmbeddedShaders)
            if (shader.name == name && shader.backend == backend && shader.stage == stage)
                return bgfx::createShader(bgfx::makeRef(shader.data, shader.size));
        return BGFX_INVALID_HANDLE;
    };
    const auto vertex = load("vertex"), fragment = load("fragment");
    if (bgfx::isValid(vertex) && bgfx::isValid(fragment)) return bgfx::createProgram(vertex, fragment, true);
    if (bgfx::isValid(vertex)) bgfx::destroy(vertex);
    if (bgfx::isValid(fragment)) bgfx::destroy(fragment);
    return BGFX_INVALID_HANDLE;
}

bgfx::VertexBufferHandle CreateFullscreenTriangle() {
    struct Vertex { float x, y, u, v; };
    const auto row0 = bgfx::getCaps()->originBottomLeft ? -1.0f : 1.0f;
    const auto triangle = std::array{Vertex{-1, row0, 0, 0}, Vertex{3, row0, 2, 0}, Vertex{-1, -3 * row0, 0, 2}};
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    return bgfx::createVertexBuffer(bgfx::copy(triangle.data(), sizeof(triangle)), layout);
}
} // namespace gfx
