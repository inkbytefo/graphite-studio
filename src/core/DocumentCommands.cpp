#include "core/DocumentCommands.h"
#include <algorithm>

namespace core::commands {
namespace {
Rect AreaOnLayer(const Document& document, const Layer& layer) {
    const Rect bounds{0, 0, document.layers.Width(), document.layers.Height()};
    if (document.selection.Empty()) return bounds;
    Rect selection = document.selection;
    selection.x -= layer.props.x;
    selection.y -= layer.props.y;
    return Intersect(selection, bounds);
}
}

void Commit(Document& document, const char* action) {
    document.layers.Touch();
    document.history.Commit(document.layers, action);
}

bool AddLayer(Document& document, LayerKind kind) {
    auto& stack = document.layers;
    LayerProperties props{kind == LayerKind::Raster ? "Layer " + std::to_string(stack.Count() + 1)
                                                     : "Brightness / Contrast"};
    props.kind = kind;
    if (!stack.Insert(stack.SelectedIndex() + 1, std::move(props))) return false;
    Commit(document, kind == LayerKind::Raster ? "New layer" : "New adjustment");
    return true;
}

bool Duplicate(Document& document) {
    if (!document.layers.Duplicate()) return false;
    Commit(document, "Duplicate layer");
    return true;
}

bool DeleteLayer(Document& document) {
    const auto* layer = document.layers.Selected();
    if (!layer || layer->props.locked || !document.layers.Remove(document.layers.SelectedIndex())) return false;
    Commit(document, "Delete layer");
    return true;
}

bool Reorder(Document& document, std::uint64_t id, int target) {
    if (!document.layers.Move(id, target)) return false;
    Commit(document, "Reorder layer");
    return true;
}

bool AddMask(Document& document) {
    auto& stack = document.layers;
    auto* layer = stack.Selected();
    if (!layer || layer->props.locked || layer->mask || !stack.HasMaskCapacity()) return false;
    Bytes pixels(std::size_t(stack.Width()) * stack.Height(), document.selection.Empty() ? 255 : 0);
    if (!document.selection.Empty()) {
        const Rect area = AreaOnLayer(document, *layer);
        for (int y = area.y; y < area.y + area.h; ++y)
            std::fill_n(pixels.data() + std::size_t(y) * stack.Width() + area.x, area.w, 255);
    }
    layer->mask = std::make_unique<Raster>(stack.Width(), stack.Height(), 1, std::move(pixels));
    stack.Select(layer->id, true);
    Commit(document, "Add layer mask");
    return true;
}

bool RemoveMask(Document& document) {
    auto* layer = document.layers.Selected();
    if (!layer || !layer->mask || layer->props.locked) return false;
    layer->mask.reset();
    document.layers.Select(layer->id);
    Commit(document, "Remove layer mask");
    return true;
}

bool InvertMask(Document& document) {
    auto* layer = document.layers.Selected();
    if (!layer || !layer->mask || layer->props.locked) return false;
    for (auto& value : layer->mask->Pixels()) value = 255 - value;
    layer->mask->Changed({0, 0, document.layers.Width(), document.layers.Height()});
    Commit(document, "Invert mask");
    return true;
}

bool CanPaint(const Document& document) {
    const auto* layer = document.layers.Selected();
    return layer && layer->props.visible && !layer->props.locked &&
        (document.layers.EditingMask() || layer->image);
}

bool ClearSelectionPixels(Document& document) {
    if (!CanPaint(document) || document.selection.Empty()) return false;
    auto& stack = document.layers;
    auto& layer = *stack.Selected();
    Raster& raster = stack.EditingMask() ? *layer.mask : *layer.image;
    const auto area = AreaOnLayer(document, layer);
    if (area.Empty()) return false;
    const int channels = raster.Channels();
    for (int y = area.y; y < area.y + area.h; ++y)
        std::fill_n(raster.Pixels().data() + (std::size_t(y) * stack.Width() + area.x) * channels,
            area.w * channels, 0);
    raster.Changed(area);
    Commit(document, "Clear selected pixels");
    return true;
}

bool CanMergeDown(const Document& document) {
    const auto& stack = document.layers;
    auto* upper = stack.Selected();
    auto* lower = stack.At(stack.SelectedIndex() - 1);
    return upper && lower && upper->image && lower->image &&
        upper->props.blend == BlendMode::Normal && lower->props.blend == BlendMode::Normal &&
        upper->props.visible && lower->props.visible && !upper->props.locked && !lower->props.locked;
}

bool CanMergeVisible(const Document& document) {
    const auto& stack = document.layers;
    int visible = 0;
    for (int i = 0; i < stack.Count(); ++i) {
        const auto& props = stack.At(i)->props;
        if (!props.visible) continue;
        if (props.locked) return false;
        ++visible;
    }
    return visible > 1;
}

} // namespace core::commands
