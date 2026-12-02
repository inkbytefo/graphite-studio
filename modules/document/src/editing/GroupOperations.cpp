#include "core/GroupOperations.h"
#include <algorithm>

namespace core {
namespace {
using Id = std::uint64_t;

bool ContentLayer(const Layer& layer) {
    return layer.props.kind == LayerKind::Raster || layer.props.kind == LayerKind::Group;
}

bool LockedInAncestry(const LayerStack& stack, const Layer& layer) {
    for (const auto* p = &layer; p; p = stack.Find(p->props.parent))
        if (p->props.locked) return true;
    return false;
}

bool VisibleInAncestry(const LayerStack& stack, const Layer& layer) {
    for (const auto* p = &layer; p; p = stack.Find(p->props.parent))
        if (!p->props.visible) return false;
    return true;
}

GroupOperationError CollectVisibleSources(const LayerStack& stack, const Layer& layer, std::vector<Id>& sources) {
    if (layer.props.locked) return GroupOperationError::Locked;
    if (!layer.props.visible) return GroupOperationError::HiddenDescendants;
    sources.push_back(layer.id);
    const Layer* base = nullptr;
    for (const auto index : stack.Children(layer.id)) {
        const auto& child = *stack.At(index);
        if (child.props.clipped) {
            if (!base) return GroupOperationError::ClippingBoundary;
        } else base = ContentLayer(child) ? &child : nullptr;
        if (const auto error = CollectVisibleSources(stack, child, sources);
            error != GroupOperationError::None) return error;
    }
    return GroupOperationError::None;
}

GroupOperationError UngroupChildrenError(const LayerStack& stack, Id id) {
    for (const auto index : stack.Children(id)) {
        const auto& child = *stack.At(index);
        if (child.props.locked) return GroupOperationError::Locked;
        if (const auto error = UngroupChildrenError(stack, child.id); error != GroupOperationError::None) return error;
    }
    return GroupOperationError::None;
}

bool HasBoundaryEffects(const LayerStack& stack, const Layer& group, std::span<const int> children) {
    if (group.mask || group.props.opacity != 1.0f || group.props.blend != BlendMode::Normal || !group.props.visible) return true;
    return std::ranges::any_of(children, [&](int index) {
        const auto& child = *stack.At(index);
        return child.props.visible && !child.props.clipped && (!ContentLayer(child) || child.props.blend != BlendMode::Normal);
    });
}
}

const char* GroupOperationMessage(GroupOperationError error) {
    using enum GroupOperationError;
    switch (error) {
    case None: return "";
    case MissingLayer: return "Select a group or a layer above an eligible sibling.";
    case Locked: return "A source layer, descendant, or parent is locked.";
    case HiddenSource: return "Show the source layer and its parent groups first.";
    case HiddenDescendants: return "A source group contains hidden layers. Show or move them out before flattening.";
    case UnsafeBlend: return "Merge Down needs normal-blend raster or group siblings; a clipped upper layer can keep its blend.";
    case ClippingBoundary: return "This would reinterpret a clipping chain. Rasterize the group or release the affected clipping first.";
    case NotEnoughLayers: return "Merge Visible needs at least two participating visible layers.";
    case EffectsConfirmation: return "Ungrouping removes the group-level appearance. Preview and confirm, or rasterize to preserve it.";
    }
    return "This layer operation is not available.";
}

GroupRenderPlan PlanGroupRender(const LayerStack& stack, GroupRenderAction action, Id id) {
    using enum GroupOperationError;
    GroupRenderPlan plan;
    plan.action = action;
    const auto reject = [&](GroupOperationError error) { plan.error = error; return plan; };
    if (!id && stack.Selected()) id = stack.Selected()->id;
    const auto* active = stack.Find(id);

    if (action == GroupRenderAction::MergeVisible) {
        const Layer* base = nullptr;
        for (const auto index : stack.Children(0)) {
            const auto& layer = *stack.At(index);
            if (layer.props.clipped) {
                if ((base && layer.props.visible != base->props.visible) || (!base && layer.props.visible))
                    return reject(ClippingBoundary);
            } else base = ContentLayer(layer) ? &layer : nullptr;
            if (!layer.props.visible) continue;
            if (const auto error = CollectVisibleSources(stack, layer, plan.sources); error != None) return reject(error);
            plan.roots.push_back(layer.id);
        }
        if (plan.sources.size() < 2) return reject(NotEnoughLayers);
        plan.output = {"Merged visible"};
        return plan;
    }

    if (!active) return reject(MissingLayer);
    if (LockedInAncestry(stack, *active)) return reject(Locked);
    if (!VisibleInAncestry(stack, *active)) return reject(HiddenSource);

    if (action == GroupRenderAction::Rasterize) {
        if (active->props.kind != LayerKind::Group) return reject(MissingLayer);
        if (const auto error = CollectVisibleSources(stack, *active, plan.sources); error != None) return reject(error);
        plan.roots.push_back(id);
        plan.output = {active->props.name};
        plan.output.parent = active->props.parent;
        plan.output.blend = active->props.blend;
        plan.output.clipped = active->props.clipped;
        return plan;
    }

    const auto* lower = stack.At(stack.Sibling(id, -1));
    if (!lower) return reject(MissingLayer);
    if (LockedInAncestry(stack, *lower)) return reject(Locked);
    if (!VisibleInAncestry(stack, *lower)) return reject(HiddenSource);
    if (lower->props.clipped) return reject(ClippingBoundary);
    if (!ContentLayer(*lower) || lower->props.blend != BlendMode::Normal ||
        (!active->props.clipped && (!ContentLayer(*active) || active->props.blend != BlendMode::Normal)))
        return reject(UnsafeBlend);
    if (const auto* next = stack.At(stack.Sibling(id, 1)); next && next->props.clipped) return reject(ClippingBoundary);

    if (const auto error = CollectVisibleSources(stack, *lower, plan.sources); error != None) return reject(error);
    if (const auto error = CollectVisibleSources(stack, *active, plan.sources); error != None) return reject(error);
    plan.roots = {lower->id, id};
    plan.output = {lower->props.name};
    plan.output.parent = lower->props.parent;
    return plan;
}

GroupOperationError ValidateUngroup(const LayerStack& stack, Id id, bool discardEffects) {
    using enum GroupOperationError;
    const auto* group = stack.Find(id);
    if (!group || group->props.kind != LayerKind::Group) return MissingLayer;
    if (LockedInAncestry(stack, *group)) return Locked;
    if (const auto error = UngroupChildrenError(stack, id); error != None) return error;
    const auto children = stack.Children(id);
    const auto* after = stack.At(stack.Sibling(id, 1));
    if (group->props.clipped || (after && after->props.clipped) ||
        (!children.empty() && stack.At(children.front())->props.clipped)) return ClippingBoundary;
    if (!discardEffects && HasBoundaryEffects(stack, *group, children)) return EffectsConfirmation;
    return None;
}

} // namespace core
