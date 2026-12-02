#pragma once

#include "core/Layer.h"
#include "gfx/Texture.h"
#include <unordered_map>

namespace render2d {

// One cache per compositor/device owner. Raster lifetime never owns a GPU resource.
class RasterTextures {
public:
    gfx::TextureView Get(const core::Raster& raster);
    void Collect();

private:
    struct Entry {
        std::weak_ptr<const int> lifetime;
        gfx::Texture texture;
        std::uint64_t revision = 0;
        bool uploaded = false;
    };
    std::unordered_map<const core::Raster*, Entry> m_Entries;
};

} // namespace render2d
