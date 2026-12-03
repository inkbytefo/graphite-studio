#include "render2d/VisibleSmudge.h"

#include "core/BrushEngine.h"
#include "render2d/Compositor.h"
#include <algorithm>

namespace render2d {
std::shared_ptr<const core::SmudgeSource> CaptureVisibleSmudge(Compositor& compositor,
    const core::LayerStack& layers) {
    const auto bounds = layers.CanvasBounds();
    constexpr std::size_t Limit = 16ULL * 1024 * 1024;
    const auto pixelCount = std::size_t(bounds.w) * bounds.h;
    if (bounds.Empty() || pixelCount > Limit) return {};
    try {
        auto result = compositor.ReadPreview(layers, std::max(bounds.w, bounds.h));
        if (result.width != bounds.w || result.height != bounds.h || result.pixels.size() != pixelCount * 4)
            return {};
        return std::make_shared<const core::SmudgeSource>(core::SmudgeSource{bounds, std::move(result.pixels)});
    } catch (const std::exception&) {
        return {};
    }
}
} // namespace render2d
