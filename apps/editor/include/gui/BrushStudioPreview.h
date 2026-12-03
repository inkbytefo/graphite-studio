#pragma once

#include "core/BrushLibrary.h"
#include "gfx/Texture.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace gui {

// Generates actual stroke swatches and hosts an isolated, unsaved paint pad.
class BrushStudioPreview {
public:
    static constexpr int ThumbnailWidth = 176, ThumbnailHeight = 45;
    void ClearThumbnails() { m_Thumbnails.clear(); }
    gfx::TextureView Thumbnail(const core::BrushDefinition& definition);
    void RenderPad(const core::BrushDefinition& draft, std::string& error);
    void CancelStroke();

private:
    void ResetPad(std::string& error);
    std::unordered_map<std::string, gfx::Texture> m_Thumbnails;
    std::unique_ptr<core::Document> m_Pad;
    core::BrushEngine m_PadEngine;
    gfx::Texture m_PadTexture;
    std::optional<std::uint64_t> m_PadTextureRevision;
    float m_PadPressure = 1.0f;
};

} // namespace gui
