#pragma once
#include "core/Layer.h"

namespace render2d {
// Draw document-space vectors into a tile of straight RGBA8 for BGFX.
bool RasterizeVectors(const core::VectorArtwork& artwork, core::Rect tile, core::Bytes& pixels);
}
