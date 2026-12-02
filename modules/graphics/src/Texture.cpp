#include "gfx/Texture.h"
#include "gfx/Device.h"
#include <cstring>
#include <limits>

namespace gfx {
Texture& Texture::operator=(Texture&& rhs) noexcept {
    if (this != &rhs) {
        Reset();
        m_View = std::exchange(rhs.m_View, {});
        m_Width = std::exchange(rhs.m_Width, 0);
        m_Height = std::exchange(rhs.m_Height, 0);
    }
    return *this;
}

bool Texture::Create(int width, int height, PixelFormat format, Sampling sampling, std::uint64_t flags) {
    Reset();
    if (!Ready() || width <= 0 || height <= 0 || width > bgfx::getCaps()->limits.maxTextureSize ||
        height > bgfx::getCaps()->limits.maxTextureSize) return false;
    flags |= BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    if (sampling == Sampling::Nearest) flags |= BGFX_SAMPLER_POINT;
    const bool gray = format == PixelFormat::Gray;
    const auto f = gray ? bgfx::TextureFormat::R8 : bgfx::TextureFormat::RGBA8;
    if (!bgfx::isTextureValid(0, false, 1, f, flags)) return false;
    m_View = {bgfx::createTexture2D(width, height, false, 1, f, flags), gray};
    m_Width = width;
    m_Height = height;
    return bool(m_View);
}

bool Texture::Upload(int x, int y, int width, int height, const void* pixels, std::size_t stride) {
    const auto row = std::size_t(width) * (m_View.gray ? 1 : 4);
    if (!m_View || !pixels || x < 0 || y < 0 || width <= 0 || height <= 0 ||
        width > m_Width - x || height > m_Height - y || stride < row ||
        row * height > std::numeric_limits<std::uint32_t>::max()) return false;
    const auto* memory = bgfx::alloc(static_cast<std::uint32_t>(row * height));
    const auto* source = static_cast<const unsigned char*>(pixels);
    for (int y = 0; y < height; ++y)
        std::memcpy(memory->data + y * row, source + y * stride, row);
    bgfx::updateTexture2D(m_View.handle, 0, 0, x, y, width, height, memory);
    return true;
}

void Texture::Reset() {
    if (m_View && Ready()) bgfx::destroy(m_View.handle);
    m_View = {};
    m_Width = m_Height = 0;
}

Surface& Surface::operator=(Surface&& rhs) noexcept {
    if (this != &rhs) {
        Reset();
        m_Texture = std::move(rhs.m_Texture);
        m_Target = std::exchange(rhs.m_Target, {bgfx::kInvalidHandle});
    }
    return *this;
}

bool Surface::Create(int width, int height) {
    Reset();
    if (!m_Texture.Create(width, height, PixelFormat::Rgba, Sampling::Linear, BGFX_TEXTURE_RT)) return false;
    const auto handle = View().handle;
    m_Target = bgfx::createFrameBuffer(1, &handle);
    if (!bgfx::isValid(m_Target)) Reset();
    return bgfx::isValid(m_Target);
}

void Surface::Reset() {
    if (bgfx::isValid(m_Target) && Ready()) bgfx::destroy(m_Target);
    m_Target = BGFX_INVALID_HANDLE;
    m_Texture.Reset();
}

std::uint32_t QueueRead(Texture& staging, TextureView source, int x, int y, int w, int h, void* destination) {
    if (!source || !staging.Create(w, h, PixelFormat::Rgba, Sampling::Nearest,
            BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK)) return UINT32_MAX;
    const auto view = NextView();
    bgfx::blit(view, {.handle=staging.View().handle}, {.handle=source.handle,
        .x=static_cast<std::uint16_t>(x), .y=static_cast<std::uint16_t>(y),
        .width=static_cast<std::uint16_t>(w), .height=static_cast<std::uint16_t>(h)});
    return bgfx::read({.handle=staging.View().handle}, destination);
}
} // namespace gfx
