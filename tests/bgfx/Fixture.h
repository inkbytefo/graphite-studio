#pragma once

#include "core/Layer.h"
#include <cstdint>

namespace parity {
struct Fixture {
    std::uint16_t width = 7, height = 5; // asymmetric, non-square, non-power-of-two
    core::Bytes below, above, mask;
    float opacity = 1.0f;
    bool multiply = false;
    int x = 0, y = 0;
};

// Storage is tightly packed, straight-alpha RGBA8, top row first.
core::Bytes RenderBgfx(const Fixture& fixture, bool vulkan, const char* shaderDirectory,
                       void* nativeDisplay, void* nativeWindow);
} // namespace parity
