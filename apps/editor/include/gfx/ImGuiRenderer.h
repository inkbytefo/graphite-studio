#pragma once
#include "gfx/Texture.h"
#include <memory>
#include <unordered_map>

struct ImDrawData;
struct ImTextureData;
namespace gfx {
class ImGuiRenderer {
public:
    ~ImGuiRenderer();
    bool Init();
    void Draw(ImDrawData& data, int width, int height);
private:
    void Update(ImTextureData& data);
    void Remove(ImTextureData& data);
    std::unordered_map<ImTextureData*, std::unique_ptr<Texture>> m_FontTextures;
    bgfx::ProgramHandle m_Program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_Sampler = BGFX_INVALID_HANDLE, m_Projection = BGFX_INVALID_HANDLE,
        m_TextureMode = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout m_Layout;
};
}
