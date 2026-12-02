#include "render2d/Compositor.h"
#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include <utility>

namespace render2d {
using core::Document;
using core::LayerStack;
using core::ValidateUngroup;
using core::GroupOperationError;
using core::GroupRenderAction;
using core::PlanGroupRender;
using core::Bytes;
namespace commands = core::commands;


bool Compositor::Merge(Document& document, bool visible) {
    auto& stack = document.layers;
    auto plan = PlanGroupRender(stack, visible ? GroupRenderAction::MergeVisible : GroupRenderAction::MergeDown);
    if (!plan) return false;
    const auto anchor = plan.roots.front();
    Bytes pixels;
    if (visible) pixels = ReadPixels(stack);
    else {
        Invalidate();
        pixels = ReadRendered(Compose(stack, stack.Index(anchor), stack.Index(plan.roots.back()) + 1,
            nullptr, plan.output.parent), stack.Width(), stack.Height());
    }
    if (!stack.ReplaceRendered(plan.sources, anchor, std::move(plan.output), std::move(pixels))) return false;
    commands::Commit(document, visible ? "Merge visible" : "Merge down");
    return true;
}

bool Compositor::RasterizeGroup(Document& document, std::uint64_t id) {
    auto& stack = document.layers;
    auto plan = PlanGroupRender(stack, GroupRenderAction::Rasterize, id);
    if (!plan) return false;
    id = plan.roots.front();
    Invalidate();
    auto pixels = ReadRendered(Compose(stack, 0, stack.Count(), nullptr, 0, stack.Find(id)), stack.Width(), stack.Height());
    if (!stack.ReplaceRendered(plan.sources, id, std::move(plan.output), std::move(pixels))) return false;
    commands::Commit(document, "Rasterize group");
    return true;
}

CompositePreview Compositor::PreviewUngroup(const Document& document, std::uint64_t id, int maxSide) {
    const auto& live = document.layers;
    if (ValidateUngroup(live, id, true) != GroupOperationError::None) return {};
    LayerStack stage(live.Width(), live.Height());
    stage.Restore(live.Capture());
    if (!stage.Ungroup(id)) return {};
    struct ClearStageCache {
        Compositor& renderer;
        ~ClearStageCache() { renderer.Invalidate(); }
    } clear{*this};
    return ReadPreview(stage, maxSide);
}

} // namespace render2d
