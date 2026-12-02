#include "core/LayerStack.h"
#include <algorithm>

namespace core {

bool LayerStack::SetResolutionPpi(int ppi) {
    if (ppi < MinPpi || ppi > MaxPpi) return false;
    if (m_ResolutionPpi != ppi) {
        m_ResolutionPpi = ppi;
        Touch();
    }
    return true;
}

Layer* LayerStack::At(int index) const {
    return index >= 0 && index < Count() ? m_Layers[index].get() : nullptr;
}

Layer* LayerStack::Find(std::uint64_t id) const {
    return At(Index(id));
}

int LayerStack::Index(std::uint64_t id) const {
    const auto it = std::find_if(m_Layers.begin(), m_Layers.end(),
        [id](const auto& layer) { return layer && layer->id == id; });
    return it == m_Layers.end() ? -1 : static_cast<int>(it - m_Layers.begin());
}

void LayerStack::Select(std::uint64_t id, bool mask) {
    if (auto* layer = Find(id)) {
        const bool editMask = mask && layer->mask;
        if (m_MultiSelected.size() == 1 && m_Selected == id && m_EditMask == editMask) return;
        m_MultiSelected.assign(1, id);
        m_Selected = id;
        m_EditMask = editMask;
        ++m_SelectionRevision;
    }
}

bool LayerStack::SelectMany(std::span<const std::uint64_t> ids) {
    if (ids.empty() || ids.size() > m_Layers.size()) return false;
    std::vector<std::uint64_t> next;
    next.reserve(ids.size());
    for (const auto id : ids) {
        if (!Find(id)) return false;
        if (std::find(next.begin(), next.end(), id) == next.end()) next.push_back(id);
    }
    if (m_MultiSelected != next || m_EditMask) {
        m_MultiSelected = std::move(next);
        m_Selected = m_MultiSelected.back();
        m_EditMask = false;
        ++m_SelectionRevision;
    }
    return true;
}

std::vector<int> LayerStack::Children(std::uint64_t parent) const {
    std::vector<int> result;
    for (int i = 0; i < Count(); ++i)
        if (At(i)->props.parent == parent) result.push_back(i);
    return result;
}

int LayerStack::Depth(std::uint64_t id) const {
    int depth = 0;
    auto* layer = Find(id);
    while (layer && layer->props.parent && depth <= MaxGroupDepth) {
        ++depth;
        layer = Find(layer->props.parent);
    }
    return depth;
}

int LayerStack::Sibling(std::uint64_t id, int direction) const {
    const auto* layer = Find(id);
    if (!layer || direction == 0) return -1;
    const int step = direction > 0 ? 1 : -1;
    for (int position = Index(id) + step; position >= 0 && position < Count(); position += step)
        if (At(position)->props.parent == layer->props.parent) return position;
    return -1;
}

int LayerStack::SubtreeDepth(std::uint64_t id) const {
    int result = 0;
    for (const int index : Children(id))
        result = std::max(result, 1 + SubtreeDepth(At(index)->id));
    return result;
}

bool LayerStack::CanReparent(std::uint64_t id, std::uint64_t parent) const {
    if (!Find(id) || id == parent) return false;
    const auto* target = Find(parent);
    if (parent && (!target || target->props.kind != LayerKind::Group)) return false;
    for (auto* item = target; item; item = Find(item->props.parent))
        if (item->id == id) return false;

    const int destinationDepth = parent ? Depth(parent) + 1 : 0;
    return destinationDepth + SubtreeDepth(id) <= MaxGroupDepth;
}

bool LayerStack::SetParent(std::uint64_t id, std::uint64_t parent) {
    if (!CanReparent(id, parent)) return false;
    auto* layer = Find(id);
    if (layer->props.parent == parent) return true;
    layer->props.parent = parent;
    Touch();
    return true;
}

bool LayerStack::Ungroup(std::uint64_t id) {
    const auto* group = Find(id);
    if (!group || group->props.kind != LayerKind::Group || group->props.locked) return false;
    const auto children = Children(id);
    if (children.empty()) return Remove(Index(id));
    const auto parent = group->props.parent;
    std::vector<std::unique_ptr<Layer>> next;
    next.reserve(m_Layers.size() - 1);
    std::vector<std::uint64_t> selected;
    selected.reserve(children.size());
    for (auto& layer : m_Layers) {
        if (!layer || layer->props.parent == id) continue;
        if (layer->id == id) {
            for (const int index : children) {
                auto child = std::move(m_Layers[index]);
                child->props.parent = parent;
                selected.push_back(child->id);
                next.push_back(std::move(child));
            }
        } else {
            next.push_back(std::move(layer));
        }
    }
    m_Layers.swap(next);
    SelectMany(selected);
    Touch();
    return true;
}

bool LayerStack::HasHierarchy() const {
    return std::any_of(m_Layers.begin(), m_Layers.end(),
        [](const auto& layer) { return layer->props.kind == LayerKind::Group || layer->props.clipped; });
}

std::size_t LayerStack::RasterBytes() const {
    std::size_t size = 0;
    for (const auto& layer : m_Layers) {
        if (layer->image) size += layer->image->Pixels().size();
        if (layer->mask) size += layer->mask->Pixels().size();
    }
    return size;
}

bool LayerStack::HasCapacity(LayerKind kind, bool mask) const {
    const std::size_t channels = (kind == LayerKind::Raster ? 4 : 0) + (mask ? 1 : 0);
    return Count() < LayerLimit && RasterBytes() + std::size_t(m_Width) * m_Height * channels <= ByteLimit;
}

bool LayerStack::HasMaskCapacity() const {
    return RasterBytes() + std::size_t(m_Width) * m_Height <= ByteLimit;
}

Layer* LayerStack::Insert(int index, LayerProperties props, Bytes image, Bytes mask) {
    if (!HasCapacity(props.kind, !mask.empty())) return nullptr;
    if (props.parent) {
        const auto* parent = Find(props.parent);
        if (!parent || parent->props.kind != LayerKind::Group || Depth(parent->id) >= MaxGroupDepth) return nullptr;
    }
    auto layer = std::make_unique<Layer>();
    layer->id = m_NextId++;
    layer->props = std::move(props);
    if (layer->props.kind == LayerKind::Raster)
        layer->image = std::make_unique<Raster>(m_Width, m_Height, 4, std::move(image));
    if (!mask.empty())
        layer->mask = std::make_unique<Raster>(m_Width, m_Height, 1, std::move(mask));
    Layer* result = layer.get();
    m_Layers.insert(m_Layers.begin() + std::clamp(index, 0, Count()), std::move(layer));
    Select(result->id);
    Touch();
    return result;
}

Layer* LayerStack::Duplicate() {
    const auto* source = Selected();
    if (!source || !HasCapacity(source->props.kind, !!source->mask) ||
        (source->props.kind == LayerKind::Group && !Children(source->id).empty())) return nullptr;
    auto props = source->props;
    props.name += " Copy";
    if (props.name.size() > 1024) props.name = "Layer Copy";
    return Insert(SelectedIndex() + 1, std::move(props),
        source->image ? source->image->Pixels() : Bytes{},
        source->mask ? source->mask->Pixels() : Bytes{});
}

bool LayerStack::Remove(int index, bool allowEmpty) {
    auto* layer = At(index);
    if (!layer || (Count() == 1 && !allowEmpty) ||
        (layer->props.kind == LayerKind::Group && !Children(layer->id).empty())) return false;
    const bool wasSelected = layer->id == m_Selected;
    std::erase(m_MultiSelected, layer->id);
    ++m_SelectionRevision;
    m_Layers.erase(m_Layers.begin() + index);
    if (wasSelected) {
        m_Selected = 0;
        m_EditMask = false;
        if (!m_MultiSelected.empty()) m_Selected = m_MultiSelected.back();
        else if (auto* next = At(std::min(index, Count() - 1))) Select(next->id);
    }
    Touch();
    return true;
}

bool LayerStack::Move(std::uint64_t id, int to) {
    const int from = Index(id);
    if (from < 0 || !At(to) || from == to || At(from)->props.parent != At(to)->props.parent) return false;
    auto layer = std::move(m_Layers[from]);
    m_Layers.erase(m_Layers.begin() + from);
    m_Layers.insert(m_Layers.begin() + to, std::move(layer));
    Touch();
    return true;
}

bool LayerStack::SetCanvasBounds(Rect bounds) {
    if (bounds.Empty() || bounds.x < 0 || bounds.y < 0 ||
        bounds.w > m_Width || bounds.h > m_Height ||
        bounds.x > m_Width - bounds.w || bounds.y > m_Height - bounds.h) return false;
    const Rect crop = bounds == SourceBounds() ? Rect{} : bounds;
    if (crop != m_Crop) {
        m_Crop = crop;
        Touch();
    }
    return true;
}

LayerStackSnapshot LayerStack::Capture() const {
    LayerStackSnapshot result{{}, m_Selected, m_EditMask, m_ResolutionPpi, m_MultiSelected, m_Crop};
    result.layers.reserve(m_Layers.size());
    for (const auto& layer : m_Layers)
        result.layers.push_back({layer->id, layer->props,
            layer->image ? layer->image->Capture() : nullptr,
            layer->mask ? layer->mask->Capture() : nullptr});
    return result;
}

void LayerStack::Restore(const LayerStackSnapshot& snapshot) {
    std::vector<std::unique_ptr<Layer>> restored;
    restored.reserve(snapshot.layers.size());
    const auto restoreRaster = [&](std::unique_ptr<Raster>& raster, const RasterSnapshot& data, int channels) {
        if (!data) {
            raster.reset();
            return;
        }
        if (!raster) raster = std::make_unique<Raster>(m_Width, m_Height, channels);
        raster->Restore(data);
    };
    for (const auto& state : snapshot.layers) {
        const int existing = Index(state.id);
        auto layer = existing >= 0 ? std::move(m_Layers[existing]) : std::make_unique<Layer>();
        layer->id = state.id;
        layer->props = state.props;
        restoreRaster(layer->image, state.image, 4);
        restoreRaster(layer->mask, state.mask, 1);
        restored.push_back(std::move(layer));
    }
    m_Layers = std::move(restored);
    m_Selected = snapshot.selected;
    m_EditMask = snapshot.editMask;
    m_ResolutionPpi = snapshot.resolutionPpi;
    m_Crop = snapshot.crop;
    m_MultiSelected = snapshot.multiSelection;
    ++m_SelectionRevision;
    Touch();
}

} // namespace core
