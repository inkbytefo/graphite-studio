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

bool AddLayer(Document& document, LayerKind kind, std::string name) {
    auto& stack = document.layers;
    if (name.empty()) name = kind == LayerKind::Raster ? "Layer " + std::to_string(stack.Count() + 1)
                                                       : LayerKindName(kind);
    if (name.size() > 1024 || name.find('\0') != std::string::npos) return false;
    LayerProperties props{std::move(name)};
    props.kind = kind;
    if (!stack.Insert(stack.SelectedIndex() + 1, std::move(props))) return false;
    Commit(document, kind == LayerKind::Raster ? "New layer" : "New adjustment");
    return true;
}

bool ValidTone(const LayerProperties& props) {
    const auto between = [](float value, float lo, float hi) { return value >= lo && value <= hi; };
    if (!between(props.brightness, -1, 1) || !between(props.contrast, -1, 1) ||
        !between(props.blackPoint, 0, 1) || !between(props.whitePoint, 0, 1) ||
        props.whitePoint - props.blackPoint < 0.001f || !between(props.gamma, 0.1f, 10.0f)) return false;
    if (props.curve.size() < 2 || props.curve.size() > MaxCurvePoints ||
        props.curve.front()[0] != 0.0f || props.curve.back()[0] != 1.0f) return false;
    float previous = -1.0f;
    for (const auto& [x, y] : props.curve) {
        if (!between(x, 0, 1) || !between(y, 0, 1) || x - previous < 0.001f) return false;
        previous = x;
    }
    float total = 0;
    for (const auto weight : props.mix) {
        if (!between(weight, 0, 1)) return false;
        total += weight;
    }
    return total >= 0.001f;
}

bool UpdateLayer(Document& document, std::uint64_t id, const LayerProperties& props, const char* historyLabel) {
    auto* layer = document.layers.Find(id);
    const auto between = [](float value, float lo, float hi) { return value >= lo && value <= hi; };
    if (!layer || props.kind != layer->props.kind || props.name.empty() || props.name.size() > 1024 ||
        props.name.find('\0') != std::string::npos || !between(props.opacity, 0, 1) ||
        !ValidTone(props) || props.x < -Document::MaxDimension || props.x > Document::MaxDimension ||
        props.y < -Document::MaxDimension || props.y > Document::MaxDimension ||
        static_cast<unsigned>(props.blend) >= static_cast<unsigned>(BlendMode::Count)) return false;
    auto locked = layer->props;
    locked.locked = props.locked;
    locked.visible = props.visible;
    if (layer->props.locked && locked != props) return false;
    if (layer->props == props) return true;
    layer->props = props;
    if (historyLabel) Commit(document, historyLabel);
    else document.layers.Touch();
    return true;
}

bool SetPrintResolution(Document& document, int ppi) {
    if (!document.layers.SetResolutionPpi(ppi)) return false;
    document.history.Commit(document.layers, "Print resolution");
    return true;
}

bool SetSelection(Document& document, Rect bounds) {
    // Intersect with 64-bit endpoints so external coordinates cannot overflow.
    const auto right = std::clamp<std::int64_t>(std::int64_t(bounds.x) + bounds.w, 0, document.layers.Width());
    const auto bottom = std::clamp<std::int64_t>(std::int64_t(bounds.y) + bounds.h, 0, document.layers.Height());
    const int left = std::clamp(bounds.x, 0, document.layers.Width());
    const int top = std::clamp(bounds.y, 0, document.layers.Height());
    const Rect clipped = right > left && bottom > top ? Rect{left, top, int(right) - left, int(bottom) - top} : Rect{};
    document.selection = clipped;
    document.selectionPixels.reset();
    return true;
}

bool RunBatch(Document& document, const std::string& name, const std::function<bool()>& apply) {
    if (document.history.Suspended()) return false;
    const auto before = document.layers.Capture();
    const auto selection = document.selection;
    const auto coverage = document.selectionPixels;
    document.history.Suspend();
    try {
        const bool succeeded = apply();
        document.history.Resume();
        if (succeeded) {
            document.history.Commit(document.layers, name);
            return true;
        }
    } catch (...) {
        document.history.Resume();
        document.layers.Restore(before);
        document.selection = selection;
        document.selectionPixels = coverage;
        throw;
    }
    document.layers.Restore(before);
    document.selection = selection;
    document.selectionPixels = coverage;
    return false;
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
            for (int x = area.x; x < area.x + area.w; ++x)
                pixels[std::size_t(y) * stack.Width() + x] = document.SelectionCoverage(x + layer->props.x, y + layer->props.y);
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
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const auto coverage = document.SelectionCoverage(x + layer.props.x, y + layer.props.y);
            auto* pixel = raster.Pixels().data() + (std::size_t(y) * stack.Width() + x) * channels;
            if (coverage == 255) std::fill_n(pixel, channels, 0);
            else pixel[channels - 1] = static_cast<unsigned char>((pixel[channels - 1] * (255 - coverage) + 127) / 255);
        }
    }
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
