#pragma once

#include <memory>

namespace core { class LayerStack; struct SmudgeSource; }
namespace render2d {
class Compositor;

// Snapshot once per stroke; use the full-resolution visible crop, not a scaled preview.
// More than 16 Mi-pixels would retain over 64 MiB of CPU data per active stroke.
std::shared_ptr<const core::SmudgeSource> CaptureVisibleSmudge(Compositor& compositor,
    const core::LayerStack& layers);
} // namespace render2d
