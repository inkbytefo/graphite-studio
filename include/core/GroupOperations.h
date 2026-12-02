#pragma once

#include "core/LayerStack.h"

namespace core {

enum class GroupRenderAction { MergeDown, MergeVisible, Rasterize };
enum class GroupOperationError {
    None, MissingLayer, Locked, HiddenSource, HiddenDescendants, UnsafeBlend,
    ClippingBoundary, NotEnoughLayers, EffectsConfirmation
};

struct GroupRenderPlan {
    GroupOperationError error = GroupOperationError::None;
    GroupRenderAction action = GroupRenderAction::MergeDown;
    std::vector<std::uint64_t> roots;
    std::vector<std::uint64_t> sources;
    LayerProperties output;
    explicit operator bool() const { return error == GroupOperationError::None; }
};

const char* GroupOperationMessage(GroupOperationError error);
GroupRenderPlan PlanGroupRender(const LayerStack& stack, GroupRenderAction action, std::uint64_t id = 0);
GroupOperationError ValidateUngroup(const LayerStack& stack, std::uint64_t id, bool discardEffects = false);

} // namespace core
