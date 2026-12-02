#include "Fixture.h"
#include <bgfx/bgfx.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace {
struct Session {
    explicit Session(bool vulkan, void* nativeDisplay, void* nativeWindow) {
        // There is no system/GUI event loop on a dedicated render thread in this test.
        bgfx::renderFrame();
        const auto required = vulkan ? bgfx::RendererType::Vulkan : bgfx::RendererType::OpenGL;
        bgfx::Init init;
        init.type = required;
        init.fallback = false;
        init.swapChain.ndt = nativeDisplay;
        init.swapChain.nwh = nativeWindow;
        init.swapChain.width = init.swapChain.height = 64;
        if (!bgfx::init(init)) throw std::runtime_error("BGFX initialization failed");
        if (bgfx::getRendererType() != required) {
            bgfx::shutdown();
            throw std::runtime_error("BGFX did not activate the requested backend");
        }
    }
    ~Session() { bgfx::shutdown(); }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
};

template <class Handle>
class Resource {
public:
    explicit Resource(Handle handle) : m_Handle(handle) {
        if (!bgfx::isValid(handle)) throw std::runtime_error("BGFX resource creation failed");
    }
    ~Resource() { bgfx::destroy(m_Handle); }
    Resource(const Resource&) = delete;
    Resource& operator=(const Resource&) = delete;
    Handle Get() const { return m_Handle; }
private:
    Handle m_Handle;
};

constexpr auto Sampling = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

bgfx::ShaderHandle LoadShader(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0 || size > 1024 * 1024) throw std::runtime_error("Invalid shader: " + path.string());
    core::Bytes bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size))
        throw std::runtime_error("Cannot read shader: " + path.string());
    return bgfx::createShader(bgfx::copy(bytes.data(), static_cast<std::uint32_t>(bytes.size())));
}

bgfx::TextureHandle MakeTexture(const parity::Fixture& fixture, bgfx::TextureFormat::Enum format,
                                std::uint64_t flags, const core::Bytes* pixels = nullptr) {
    if (!bgfx::isTextureValid(0, false, 1, format, flags | Sampling))
        throw std::runtime_error("Required BGFX texture format/usage is not supported");
    const auto* data = pixels ? bgfx::copy(pixels->data(), static_cast<std::uint32_t>(pixels->size())) : nullptr;
    return bgfx::createTexture2D(fixture.width, fixture.height, false, 1, format, flags | Sampling, data);
}
} // namespace

core::Bytes parity::RenderBgfx(const Fixture& fixture, bool vulkan, const char* shaderDirectory,
                              void* nativeDisplay, void* nativeWindow) {
    // Keep readback storage alive until bgfx::shutdown(), even on an exception.
    core::Bytes output(std::size_t(fixture.width) * fixture.height * 4, 0xcd);
    const Session session(vulkan, nativeDisplay, nativeWindow);
    const auto* caps = bgfx::getCaps();

    const auto shaders = std::filesystem::path(shaderDirectory) / (vulkan ? "spirv" : "glsl");
    const Resource vertex(LoadShader(shaders / "vs_composite.bin"));
    const Resource fragment(LoadShader(shaders / "fs_composite.bin"));
    const Resource program(bgfx::createProgram(vertex.Get(), fragment.Get()));
    const Resource below(MakeTexture(fixture, bgfx::TextureFormat::RGBA8, 0, &fixture.below));
    const Resource above(MakeTexture(fixture, bgfx::TextureFormat::RGBA8, 0, &fixture.above));
    const auto opaque = core::Bytes(std::size_t(fixture.width) * fixture.height, 255);
    const Resource mask(MakeTexture(fixture, bgfx::TextureFormat::R8, 0, fixture.mask.empty() ? &opaque : &fixture.mask));
    const Resource surface(MakeTexture(fixture, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT));
    const auto surfaceHandle = surface.Get();
    const Resource framebuffer(bgfx::createFrameBuffer(1, &surfaceHandle));
    const Resource staging(MakeTexture(fixture, bgfx::TextureFormat::RGBA8,
        BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK));

    const Resource belowSampler(bgfx::createUniform("s_below", bgfx::UniformType::Sampler));
    const Resource aboveSampler(bgfx::createUniform("s_above", bgfx::UniformType::Sampler));
    const Resource maskSampler(bgfx::createUniform("s_mask", bgfx::UniformType::Sampler));
    const Resource sizeUniform(bgfx::createUniform("u_sizeAndOffset", bgfx::UniformType::Vec4));
    const Resource paramsUniform(bgfx::createUniform("u_params", bgfx::UniformType::Vec4));

    struct Vertex { float x, y, u, v; };
    // The logical top row is stored at physical texel y=0 on both APIs, independent of
    // where y=0 is displayed. Align the offscreen pass to that texture-memory origin.
    const auto row0 = caps->originBottomLeft ? -1.0f : 1.0f;
    const auto triangle = std::array{Vertex{-1, row0, 0, 0}, Vertex{3, row0, 2, 0},
                                     Vertex{-1, -3 * row0, 0, 2}};
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const Resource vertices(bgfx::createVertexBuffer(bgfx::copy(triangle.data(), sizeof(triangle)), layout));

    constexpr bgfx::ViewId draw = 0, transfer = 1;
    bgfx::setViewRect(draw, 0, 0, fixture.width, fixture.height);
    bgfx::setViewFrameBuffer(draw, framebuffer.Get());
    bgfx::setVertexBuffer(0, vertices.Get());
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::setTexture(0, belowSampler.Get(), below.Get());
    bgfx::setTexture(1, aboveSampler.Get(), above.Get());
    bgfx::setTexture(2, maskSampler.Get(), mask.Get());
    const float sizeAndOffset[]{float(fixture.width), float(fixture.height), float(fixture.x), float(fixture.y)};
    const float params[]{fixture.opacity, fixture.multiply ? 1.0f : 0.0f, fixture.mask.empty() ? 0.0f : 1.0f, 0.0f};
    bgfx::setUniform(sizeUniform.Get(), sizeAndOffset);
    bgfx::setUniform(paramsUniform.Get(), params);
    bgfx::submit(draw, program.Get());
    bgfx::blit(transfer, {.handle = staging.Get()}, {.handle = surface.Get()});
    const auto ready = bgfx::read({.handle = staging.Get()}, output.data());
    if (ready == UINT32_MAX) throw std::runtime_error("BGFX rejected readback");
    for (int attempts = 0; attempts < 12; ++attempts)
        if (bgfx::frame() >= ready) return output;
    throw std::runtime_error("BGFX readback did not complete");
}
