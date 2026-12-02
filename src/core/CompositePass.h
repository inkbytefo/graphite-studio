#pragma once
#include "core/Layer.h"
#include <array>

namespace core {
// GPU execution only: the caller orders layers, clipping, groups and tiles.
class CompositePass {
public:
    ~CompositePass();
    bool Init();
    void Clear(const gfx::Surface& out, int width, int height);
    void Draw(const gfx::Surface& out, gfx::TextureView below, gfx::TextureView content,
              gfx::TextureView mask, const LayerProperties& props, Rect tile, int canvasW, int canvasH,
              bool preserveAlpha, bool tiledContent);
    void Scale(const gfx::Surface& out, gfx::TextureView input, Rect bounds, int sourceW, int sourceH,
               int outW, int outH, gfx::Sampling sampling);
private:
    enum Uniform { Below, Content, Mask, Layer, Tile, Canvas, InverseX, InverseY, Tone, Levels,
                   Mix, Counts, Curves, Preview, PreviewUv, Count };
    gfx::Texture m_Transparent;
    std::array<bgfx::UniformHandle, Count> m_Uniforms{};
    bgfx::ProgramHandle m_Composite = BGFX_INVALID_HANDLE, m_Scale = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle m_Triangle = BGFX_INVALID_HANDLE;
    bool m_Initialized = false;
};
}
