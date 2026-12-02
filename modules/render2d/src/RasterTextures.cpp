#include "render2d/RasterTextures.h"

namespace render2d {

void RasterTextures::Collect() {
    std::erase_if(m_Entries, [](const auto& item) { return item.second.lifetime.expired(); });
}

gfx::TextureView RasterTextures::Get(const core::Raster& raster) {
    auto [it, created] = m_Entries.try_emplace(&raster);
    auto& entry = it->second;
    if (created || entry.lifetime.expired()) {
        entry = {};
        entry.lifetime = raster.Lifetime();
    }
    const int width = raster.Width(), height = raster.Height(), channels = raster.Channels();
    if (!entry.texture.View() && !entry.texture.Create(width, height,
            channels == 1 ? gfx::PixelFormat::Gray : gfx::PixelFormat::Rgba)) return {};
    const core::Rect bounds = entry.uploaded ? raster.ChangesSince(entry.revision)
                                             : core::Rect{0, 0, width, height};
    if (!bounds.Empty()) {
        const auto offset = (std::size_t(bounds.y) * width + bounds.x) * channels;
        if (!entry.texture.Upload(bounds.x, bounds.y, bounds.w, bounds.h, raster.Pixels().data() + offset,
                                  std::size_t(width) * channels)) return {};
        entry.uploaded = true;
        entry.revision = raster.Revision();
    }
    return entry.texture.View();
}

} // namespace render2d
