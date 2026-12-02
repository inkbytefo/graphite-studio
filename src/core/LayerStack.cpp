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
        m_Selected = id;
        m_EditMask = mask && layer->mask;
    }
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
    if (!source || !HasCapacity(source->props.kind, !!source->mask)) return nullptr;
    auto props = source->props;
    props.name += " Copy";
    if (props.name.size() > 1024) props.name = "Layer Copy";
    return Insert(SelectedIndex() + 1, std::move(props),
        source->image ? source->image->Pixels() : Bytes{},
        source->mask ? source->mask->Pixels() : Bytes{});
}

bool LayerStack::Remove(int index, bool allowEmpty) {
    auto* layer = At(index);
    if (!layer || (Count() == 1 && !allowEmpty)) return false;
    const bool wasSelected = layer->id == m_Selected;
    m_Layers.erase(m_Layers.begin() + index);
    if (wasSelected) {
        m_Selected = 0;
        m_EditMask = false;
        if (auto* next = At(std::min(index, Count() - 1))) Select(next->id);
    }
    Touch();
    return true;
}

bool LayerStack::Move(std::uint64_t id, int to) {
    const int from = Index(id);
    if (from < 0 || !At(to) || from == to) return false;
    auto layer = std::move(m_Layers[from]);
    m_Layers.erase(m_Layers.begin() + from);
    m_Layers.insert(m_Layers.begin() + to, std::move(layer));
    Touch();
    return true;
}

LayerStackSnapshot LayerStack::Capture() const {
    LayerStackSnapshot result{{}, m_Selected, m_EditMask, m_ResolutionPpi};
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
    Touch();
}

} // namespace core
