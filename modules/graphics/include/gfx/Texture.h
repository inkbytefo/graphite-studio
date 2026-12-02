#pragma once

#include <bgfx/bgfx.h>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace gfx {
enum class PixelFormat { Rgba, Gray };
enum class Sampling { Nearest, Linear };

struct TextureView {
    bgfx::TextureHandle handle = BGFX_INVALID_HANDLE;
    bool gray = false;
    explicit operator bool() const { return bgfx::isValid(handle); }
    std::uint64_t UiId() const { return *this ? (unsigned(handle.idx) + 1) | (gray ? 0x10000ULL : 0) : 0; }
    friend bool operator==(TextureView a, TextureView b) { return a.handle.idx == b.handle.idx; }
    static TextureView FromUiId(std::uint64_t id) { return {{static_cast<std::uint16_t>((id & 0xffff) - 1)}, (id & 0x10000) != 0}; }
};

class Texture {
public:
    Texture() = default;
    ~Texture() { Reset(); }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&& rhs) noexcept { *this = std::move(rhs); }
    Texture& operator=(Texture&& rhs) noexcept;
    bool Create(int width, int height, PixelFormat format = PixelFormat::Rgba,
                Sampling sampling = Sampling::Nearest, std::uint64_t flags = 0);
    bool Upload(int x, int y, int width, int height, const void* pixels, std::size_t rowBytes);
    void Reset();
    TextureView View() const { return m_View; }
    std::uint64_t UiId() const { return m_View.UiId(); }
private:
    TextureView m_View;
    int m_Width = 0, m_Height = 0;
};

class Surface {
public:
    Surface() = default;
    ~Surface() { Reset(); }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
    Surface(Surface&& rhs) noexcept { *this = std::move(rhs); }
    Surface& operator=(Surface&& rhs) noexcept;
    bool Create(int width, int height);
    void Reset();
    TextureView View() const { return m_Texture.View(); }
    bgfx::FrameBufferHandle Target() const { return m_Target; }
private:
    Texture m_Texture;
    bgfx::FrameBufferHandle m_Target = BGFX_INVALID_HANDLE;
};

std::uint32_t QueueRead(Texture& staging, TextureView source, int x, int y, int w, int h, void* destination);
} // namespace gfx
