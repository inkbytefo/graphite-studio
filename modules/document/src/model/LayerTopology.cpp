#include "core/LayerStack.h"
#include <algorithm>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

namespace core {
namespace {
using Id = std::uint64_t;
using Ids = std::unordered_set<Id>;

struct Node {
    Id id, parent;
    LayerKind kind;
    bool clipped, locked;
};
using Layout = std::vector<Node>;

Layout ReadLayout(const LayerStack& stack) {
    Layout result;
    result.reserve(stack.Count());
    for (int i = 0; i < stack.Count(); ++i) {
        const auto* layer = stack.At(i);
        const auto& p = layer->props;
        result.push_back({layer->id, p.parent, p.kind, p.clipped, p.locked});
    }
    return result;
}

const Node* FindNode(const Layout& layout, Id id) {
    const auto it = std::ranges::find(layout, id, &Node::id);
    return it == layout.end() ? nullptr : &*it;
}

bool LockedInAncestry(const Layout& layout, Id id) {
    for (auto* p = FindNode(layout, id); p; p = FindNode(layout, p->parent))
        if (p->locked) return true;
    return false;
}

bool HasAncestor(const Layout& layout, const Node& node, const Ids& candidates) {
    for (auto* p = FindNode(layout, node.parent); p; p = FindNode(layout, p->parent))
        if (candidates.contains(p->id)) return true;
    return false;
}

void CollectSubtree(const Layout& layout, Id root, std::vector<Id>& out) {
    out.push_back(root);
    for (const auto& n : layout)
        if (n.parent == root) CollectSubtree(layout, n.id, out);
}

void CollectSelectedRoots(const Layout& layout, Id parent, const Ids& requested, std::vector<Id>& roots) {
    for (const auto& n : layout) {
        if (n.parent != parent) continue;
        if (requested.contains(n.id)) roots.push_back(n.id);
        else if (n.kind == LayerKind::Group) CollectSelectedRoots(layout, n.id, requested, roots);
    }
}

// Match compositor semantics: a chain is local to a sibling list; an adjustment
// breaks the chain. Track the actual base ID, not merely whether a base exists.
std::unordered_map<Id, Id> ClippingBases(const Layout& layout) {
    std::unordered_map<Id, Id> current, assignments;
    for (const auto& node : layout) {
        if (node.clipped) assignments[node.id] = current[node.parent];
        else if (node.kind == LayerKind::Raster || node.kind == LayerKind::Group) current[node.parent] = node.id;
        else current[node.parent] = 0;
    }
    return assignments;
}

bool KeepsClipping(const Layout& before, const Layout& after) {
    const auto oldBases = ClippingBases(before);
    for (const auto& [clip, base] : ClippingBases(after)) {
        const auto original = oldBases.find(clip);
        if (original != oldBases.end() && original->second != base) return false;
    }
    return true;
}

bool SameSiblingOrder(const Layout& before, const Layout& after) {
    const auto siblings = [](const Layout& layout) {
        std::unordered_map<Id, std::vector<Id>> result;
        for (const auto& node : layout) result[node.parent].push_back(node.id);
        return result;
    };
    return siblings(before) == siblings(after);
}

struct MovePlan {
    LayerTreeError error;
    Layout layout;
};

MovePlan PlanMove(const LayerStack& stack, std::span<const Id> ids, LayerDrop drop) {
    using enum LayerTreeError;
    if (ids.empty() || ids.size() > static_cast<std::size_t>(stack.Count())) return {InvalidTarget, {}};
    const auto old = ReadLayout(stack);
    const Ids requested(ids.begin(), ids.end());
    for (const auto id : requested)
        if (!FindNode(old, id)) return {InvalidTarget, {}};
    std::vector<Id> roots;
    CollectSelectedRoots(old, 0, requested, roots);
    const Ids movingRoots(roots.begin(), roots.end());
    const bool into = drop.placement == LayerPlacement::Into;
    const auto* target = FindNode(old, drop.target);
    if ((!target && (!into || drop.target)) ||
        (target && ((into && target->kind != LayerKind::Group) || movingRoots.contains(target->id) ||
            HasAncestor(old, *target, movingRoots)))) return {InvalidTarget, {}};
    const Id parent = into ? drop.target : target->parent;
    if (LockedInAncestry(old, parent)) return {Locked, {}};
    if (std::ranges::any_of(old, [&](const Node& n) { return n.locked && HasAncestor(old, n, movingRoots); }))
        return {Locked, {}};
    for (const auto root : roots) {
        if (LockedInAncestry(old, root)) return {Locked, {}};
        if ((parent ? stack.Depth(parent) + 1 : 0) + stack.SubtreeDepth(root) > LayerStack::MaxGroupDepth)
            return {DepthLimit, {}};
    }

    Layout next = old;
    std::erase_if(next, [&](const Node& n) { return movingRoots.contains(n.id); });
    auto where = next.end();
    if (!into) {
        where = std::ranges::find(next, drop.target, &Node::id);
        if (drop.placement == LayerPlacement::Above) ++where;
    } else {
        const auto last = std::find_if(next.rbegin(), next.rend(), [&](const Node& n) { return n.parent == parent; });
        if (last != next.rend()) where = last.base();
    }
    Layout block;
    block.reserve(roots.size());
    for (const auto root : roots) {
        auto node = *FindNode(old, root);
        node.parent = parent;
        block.push_back(node);
    }
    next.insert(where, block.begin(), block.end());
    if (!KeepsClipping(old, next)) return {ClippingChain, {}};
    if (SameSiblingOrder(old, next)) return {NoChange, {}};
    return {None, std::move(next)};
}

struct DeletePlan {
    LayerTreeError error;
    Ids ids;
};

DeletePlan PlanDelete(const LayerStack& stack, Id id) {
    using enum LayerTreeError;
    const auto layout = ReadLayout(stack);
    if (!FindNode(layout, id)) return {InvalidTarget, {}};
    if (LockedInAncestry(layout, id)) return {Locked, {}};
    std::vector<Id> subtree;
    CollectSubtree(layout, id, subtree);
    Ids ids(subtree.begin(), subtree.end());
    for (const auto child : ids)
        if (FindNode(layout, child)->locked) return {Locked, {}};
    if (ids.size() == layout.size()) return {LastLayer, {}};
    Layout next = layout;
    std::erase_if(next, [&](const Node& n) { return ids.contains(n.id); });
    if (!KeepsClipping(layout, next)) return {ClippingChain, {}};
    return {None, std::move(ids)};
}
} // namespace

const char* LayerTreeMessage(LayerTreeError error) {
    using enum LayerTreeError;
    switch (error) {
    case None: return "";
    case InvalidTarget: return "Choose a valid target outside the selected subtrees.";
    case Locked: return "A layer, descendant or destination group is locked.";
    case DepthLimit: return "The move would exceed the group nesting limit.";
    case ClippingChain: return "This would change a clipping base. Move the base and its clipped layers together.";
    case Capacity: return "The duplicate would exceed the layer count or storage limit.";
    case LastLayer: return "A document must keep at least one layer.";
    case NoChange: return "The layers are already in this position.";
    }
    return "Could not edit the layer tree.";
}

LayerTreeError LayerStack::ValidateDuplicate(Id id) const {
    using enum LayerTreeError;
    const auto layout = ReadLayout(*this);
    const auto* source = FindNode(layout, id);
    if (!source) return InvalidTarget;
    if (LockedInAncestry(layout, source->parent)) return Locked;
    std::vector<Id> subtree;
    CollectSubtree(layout, id, subtree);
    if (Count() + subtree.size() > LayerLimit) return Capacity;
    std::size_t extra = 0;
    for (const auto child : subtree) {
        const auto* layer = this->Find(child);
        if (layer->image) extra += layer->image->Pixels().size();
        if (layer->mask) extra += layer->mask->Pixels().size();
        if (layer->props.vectors) extra += VectorBytes(*layer->props.vectors);
    }
    return StorageBytes() + extra > ByteLimit ? Capacity : None;
}

Layer* LayerStack::DuplicateSubtree(Id id) {
    if (ValidateDuplicate(id) != LayerTreeError::None) return nullptr;
    const auto layout = ReadLayout(*this);
    std::vector<Id> subtree;
    CollectSubtree(layout, id, subtree);
    std::unordered_map<Id, Id> remap;
    std::vector<std::unique_ptr<Layer>> copies;
    copies.reserve(subtree.size());
    auto nextId = m_NextId;
    for (const auto originalId : subtree) {
        const auto* source = Find(originalId);
        auto layer = std::make_unique<Layer>();
        layer->id = nextId++;
        remap.emplace(originalId, layer->id);
        layer->props = source->props;
        if (originalId == id) {
            layer->props.name += " Copy";
            if (layer->props.name.size() > 1024) layer->props.name = "Layer Copy";
        } else layer->props.parent = remap.at(source->props.parent);
        if (source->image) layer->image = std::make_unique<Raster>(Width(), Height(), 4, source->image->Pixels());
        if (source->mask) layer->mask = std::make_unique<Raster>(Width(), Height(), 1, source->mask->Pixels());
        copies.push_back(std::move(layer));
    }
    // Insert after existing clipped followers: a new base must not steal their chain.
    int insertion = Index(id) + 1;
    const auto parent = Find(id)->props.parent;
    for (int i = insertion; i < Count(); ++i) {
        const auto& props = At(i)->props;
        if (props.parent != parent) continue;
        if (!props.clipped) break;
        insertion = i + 1;
    }
    auto* result = copies.front().get();
    m_Layers.reserve(m_Layers.size() + copies.size());
    m_Layers.insert(m_Layers.begin() + insertion, std::make_move_iterator(copies.begin()), std::make_move_iterator(copies.end()));
    m_NextId = nextId;
    Select(result->id);
    Touch();
    return result;
}

LayerTreeError LayerStack::ValidateDelete(Id id) const {
    return PlanDelete(*this, id).error;
}

bool LayerStack::DeleteSubtree(Id id) {
    auto plan = PlanDelete(*this, id);
    if (plan.error != LayerTreeError::None) return false;
    const auto parent = Find(id)->props.parent;
    Id fallback = 0;
    for (int i = Index(id) + 1; i < Count() && !fallback; ++i)
        if (At(i)->props.parent == parent && !plan.ids.contains(At(i)->id)) fallback = At(i)->id;
    for (int i = Index(id) - 1; i >= 0 && !fallback; --i)
        if (At(i)->props.parent == parent && !plan.ids.contains(At(i)->id)) fallback = At(i)->id;
    if (!fallback) fallback = parent;
    // Allocate the replacement selection before mutating the stack.
    auto retained = m_MultiSelected;
    std::erase_if(retained, [&](Id selected) { return plan.ids.contains(selected); });
    const bool activeRemoved = plan.ids.contains(m_Selected);
    if (activeRemoved && retained.empty()) {
        if (!fallback) {
            const auto firstSurvivor = std::ranges::find_if(m_Layers,
                [&](const auto& layer) { return !plan.ids.contains(layer->id); });
            // PlanDelete rejects deleting every layer.
            fallback = (*firstSurvivor)->id;
        }
        retained.push_back(fallback);
    }
    std::erase_if(m_Layers, [&](const auto& layer) { return plan.ids.contains(layer->id); });
    if (activeRemoved || retained != m_MultiSelected) {
        if (activeRemoved) {
            m_Selected = retained.back();
            m_EditMask = false;
        }
        m_MultiSelected.swap(retained);
        ++m_SelectionRevision;
    }
    Touch();
    return true;
}

bool LayerStack::ReplaceRendered(std::span<const Id> sources, Id anchor, LayerProperties props, Bytes pixels) {
    const Ids removed(sources.begin(), sources.end());
    if (!removed.contains(anchor) || !Find(anchor) || removed.contains(props.parent) ||
        props.kind != LayerKind::Raster || pixels.size() != std::size_t(Width()) * Height() * 4) return false;
    std::size_t bytes = pixels.size();
    for (const auto& layer : m_Layers) {
        if (removed.contains(layer->id)) continue;
        if (removed.contains(layer->props.parent)) return false;
        if (layer->image) bytes += layer->image->Pixels().size();
        if (layer->mask) bytes += layer->mask->Pixels().size();
    }
    if (bytes > ByteLimit) return false;
    auto replacement = std::make_unique<Layer>();
    replacement->id = anchor;
    replacement->props = std::move(props);
    replacement->image = std::make_unique<Raster>(Width(), Height(), 4, std::move(pixels));
    // Allocate before changing the live tree. Keep the surviving anchor ID so an external
    // clipping chain attached to a rasterized group still points to the same base.
    std::vector<std::unique_ptr<Layer>> next;
    next.reserve(m_Layers.size());
    for (auto& layer : m_Layers) {
        if (layer->id == anchor) next.push_back(std::move(replacement));
        else if (!removed.contains(layer->id)) next.push_back(std::move(layer));
    }
    m_Layers.swap(next);
    Select(anchor);
    Touch();
    return true;
}

LayerTreeError LayerStack::ValidateMove(std::span<const Id> ids, LayerDrop drop) const {
    return PlanMove(*this, ids, drop).error;
}

LayerTreeError LayerStack::MoveSubtrees(std::span<const Id> ids, LayerDrop drop) {
    auto plan = PlanMove(*this, ids, drop);
    if (plan.error != LayerTreeError::None) return plan.error;
    std::vector<std::unique_ptr<Layer>> reordered;
    reordered.reserve(m_Layers.size());
    for (const auto& node : plan.layout) {
        auto& layer = m_Layers[Index(node.id)];
        layer->props.parent = node.parent;
        reordered.push_back(std::move(layer));
    }
    m_Layers.swap(reordered);
    Touch();
    return LayerTreeError::None;
}

} // namespace core
