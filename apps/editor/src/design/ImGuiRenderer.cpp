#include "gfx/ImGuiRenderer.h"
#include "gfx/Device.h"
#include <imgui.h>
#include <algorithm>
#include <cstring>

namespace gfx {
bool ImGuiRenderer::Init() {
    m_Program = Program("gui");
    if (!bgfx::isValid(m_Program)) return false;
    m_Sampler = bgfx::createUniform("s_gui", bgfx::UniformType::Sampler);
    m_Projection = bgfx::createUniform("u_guiTransform", bgfx::UniformType::Vec4);
    m_TextureMode = bgfx::createUniform("u_guiMode", bgfx::UniformType::Vec4);
    m_Layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    static_assert(sizeof(ImDrawVert) == 20);
    auto& io = ImGui::GetIO();
    io.BackendRendererName = "graphite_bgfx";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
    const auto max = bgfx::getCaps()->limits.maxTextureSize;
    ImGui::GetPlatformIO().Renderer_TextureMaxWidth = max;
    ImGui::GetPlatformIO().Renderer_TextureMaxHeight = max;
    return true;
}

ImGuiRenderer::~ImGuiRenderer() {
    if (ImGui::GetCurrentContext()) {
        while (!m_FontTextures.empty()) Remove(*m_FontTextures.begin()->first);
        auto& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset);
    }
    for (const auto handle : {m_Sampler, m_Projection, m_TextureMode})
        if (bgfx::isValid(handle)) bgfx::destroy(handle);
    if (bgfx::isValid(m_Program)) bgfx::destroy(m_Program);
}

void ImGuiRenderer::Remove(ImTextureData& data) {
    m_FontTextures.erase(&data);
    data.SetTexID(ImTextureID_Invalid);
    data.SetStatus(ImTextureStatus_Destroyed);
}

void ImGuiRenderer::Update(ImTextureData& data) {
    if (data.Status == ImTextureStatus_WantCreate) {
        if (data.Format != ImTextureFormat_RGBA32) return;
        auto texture = std::make_unique<Texture>();
        if (!texture->Create(data.Width, data.Height, PixelFormat::Rgba, Sampling::Linear) ||
            !texture->Upload(0, 0, data.Width, data.Height, data.GetPixels(), data.GetPitch())) return;
        data.SetTexID(texture->UiId());
        data.SetStatus(ImTextureStatus_OK);
        m_FontTextures.insert_or_assign(&data, std::move(texture));
    } else if (data.Status == ImTextureStatus_WantUpdates) {
        const auto found = m_FontTextures.find(&data);
        if (found == m_FontTextures.end()) return;
        for (auto rect : data.Updates)
            if (!found->second->Upload(rect.x, rect.y, rect.w, rect.h,
                data.GetPixelsAt(rect.x, rect.y), data.GetPitch())) return;
        data.SetStatus(ImTextureStatus_OK);
    } else if (data.Status == ImTextureStatus_WantDestroy && data.UnusedFrames > 0) Remove(data);
}

void ImGuiRenderer::Draw(ImDrawData& data, int width, int height) {
    if (width <= 0 || height <= 0 || data.DisplaySize.x <= 0 || data.DisplaySize.y <= 0) return;
    if (data.Textures) for (auto* tex : *data.Textures) if (tex->Status != ImTextureStatus_OK) Update(*tex);
    const auto view = PresentView();
    bgfx::resetView(view);
    bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(view, 0, 0, width, height);
    bgfx::setViewClear(view, BGFX_CLEAR_COLOR, 0x141413ff);
    bgfx::touch(view);
    const float projection[]{2 / data.DisplaySize.x, -2 / data.DisplaySize.y,
        -1 - 2 * data.DisplayPos.x / data.DisplaySize.x, 1 + 2 * data.DisplayPos.y / data.DisplaySize.y};
    for (const auto* list : data.CmdLists) {
        const auto count = static_cast<std::uint32_t>(list->VtxBuffer.Size);
        const auto num = static_cast<std::uint32_t>(list->IdxBuffer.Size);
        if (!count || !num) continue;
        bgfx::TransientVertexBuffer vb{};
        bgfx::TransientIndexBuffer ib{};
        if (!bgfx::allocTransientBuffers(&vb, m_Layout, count, &ib, num, sizeof(ImDrawIdx) == 4)) break;
        std::memcpy(vb.data, list->VtxBuffer.Data, count * sizeof(ImDrawVert));
        std::memcpy(ib.data, list->IdxBuffer.Data, num * sizeof(ImDrawIdx));
        for (const auto& cmd : list->CmdBuffer) {
            if (cmd.UserCallback) {
                if (cmd.UserCallback != ImDrawCallback_ResetRenderState) cmd.UserCallback(list, &cmd);
                continue;
            }
            const auto clip = [&](float value, float origin, float scale, int max) {
                return std::clamp(static_cast<int>((value - origin) * scale), 0, max);
            };
            const auto x = clip(cmd.ClipRect.x, data.DisplayPos.x, data.FramebufferScale.x, width);
            const auto y = clip(cmd.ClipRect.y, data.DisplayPos.y, data.FramebufferScale.y, height);
            const auto right = clip(cmd.ClipRect.z, data.DisplayPos.x, data.FramebufferScale.x, width);
            const auto bottom = clip(cmd.ClipRect.w, data.DisplayPos.y, data.FramebufferScale.y, height);
            if (x >= right || y >= bottom || cmd.VtxOffset >= count || !cmd.ElemCount ||
                cmd.IdxOffset > num || cmd.ElemCount > num - cmd.IdxOffset) continue;
            const auto tex = TextureView::FromUiId(cmd.GetTexID());
            if (!tex) continue;
            const float mode[]{tex.gray ? 1.0f : 0.0f, 0, 0, 0};
            bgfx::setScissor(x, y, right - x, bottom - y);
            bgfx::setUniform(m_Projection, projection);
            bgfx::setUniform(m_TextureMode, mode);
            bgfx::setTexture(0, m_Sampler, tex.handle);
            bgfx::setVertexBuffer(0, &vb, cmd.VtxOffset, count - cmd.VtxOffset);
            bgfx::setIndexBuffer(&ib, cmd.IdxOffset, cmd.ElemCount);
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ALPHA);
            bgfx::submit(view, m_Program);
        }
    }
}
} // namespace gfx
