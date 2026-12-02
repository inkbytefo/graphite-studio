#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include <algorithm>

namespace core::commands {
namespace {
Rect AreaOnLayer(const Document& document, const Layer& layer) {
    const Rect bounds{0, 0, document.layers.Width(), document.layers.Height()};
    if (document.selection.Empty()) return bounds;
    Rect selection = document.selection;
    const auto& props = layer.props;
    return Intersect(CanvasToLayer(props.x, props.y, props.affine).Bounds(selection), bounds);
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
    int index = stack.SelectedIndex() + 1;
    if (const auto* selected = stack.Selected()) {
        if (selected->props.kind == LayerKind::Group) {
            props.parent = selected->id;
            const auto children = stack.Children(selected->id);
            if (!children.empty()) index = children.back() + 1;
        } else props.parent = selected->props.parent;
    }
    if (const auto* parent = stack.Find(props.parent); parent && parent->props.locked) return false;
    if (!stack.Insert(index, std::move(props))) return false;
    Commit(document, kind == LayerKind::Group ? "New group" : kind == LayerKind::Raster ? "New layer" : "New adjustment");
    return true;
}

bool ValidTone(const LayerProperties& props) {
    const auto between = [](float value, float lo, float hi) { return value >= lo && value <= hi; };
    if (!between(props.brightness, -1, 1) || !between(props.contrast, -1, 1) ||
        !between(props.blackPoint, 0, 1) || !between(props.whitePoint, 0, 1) ||
        props.whitePoint - props.blackPoint < 0.001f || !between(props.gamma, 0.1f, 10.0f)) return false;
    if (!between(props.hue, -180, 180) || !between(props.saturation, -1, 1) ||
        (props.kind != LayerKind::HueSaturation && (props.hue != 0 || props.saturation != 0))) return false;
    const auto validCurve = [&](const ToneCurve& curve) {
        if (curve.size() < 2 || curve.size() > MaxCurvePoints ||
            curve.front()[0] != 0.0f || curve.back()[0] != 1.0f) return false;
        float previous = -1.0f;
        for (const auto& [x, y] : curve) {
            if (!between(x, 0, 1) || !between(y, 0, 1) || x - previous < 0.001f) return false;
            previous = x;
        }
        return true;
    };
    if (!validCurve(props.curve) || !std::all_of(props.channelCurves.begin(), props.channelCurves.end(), validCurve))
        return false;
    if (props.kind != LayerKind::Curves && std::any_of(props.channelCurves.begin(), props.channelCurves.end(),
        [](const auto& curve) { return curve != IdentityToneCurve; })) return false;
    float total = 0;
    for (const auto weight : props.mix) {
        if (!between(weight, 0, 1)) return false;
        total += weight;
    }
    return total >= 0.001f;
}

std::span<const TonePreset> TonePresets(LayerKind kind) {
    static constexpr TonePreset brightness[] = {{"reset", "Reset"}, {"lift", "Lift shadows"}};
    static constexpr TonePreset levels[] = {{"reset", "Reset"}, {"contrast", "Expand contrast"}};
    static constexpr TonePreset curves[] = {{"reset", "Reset all channels"}, {"soft_contrast", "Soft contrast"}};
    static constexpr TonePreset mix[] = {{"reset", "Reset"}, {"red_filter", "Red filter"}};
    static constexpr TonePreset hue[] = {{"reset", "Reset"}, {"desaturate", "Desaturate"}, {"vivid", "Vivid"}};
    switch (kind) {
    case LayerKind::BrightnessContrast: return brightness;
    case LayerKind::Levels: return levels;
    case LayerKind::Curves: return curves;
    case LayerKind::BlackWhite: return mix;
    case LayerKind::HueSaturation: return hue;
    default: return {};
    }
}

bool SetTonePreset(Document& document, std::uint64_t id, std::string_view preset) {
    const auto* layer = document.layers.Find(id);
    if (!layer || layer->props.locked) return false;
    auto props = layer->props;
    const auto presets = TonePresets(props.kind);
    if (std::none_of(presets.begin(), presets.end(), [&](const auto& item) { return item.id == preset; })) return false;
    const bool reset = preset == "reset";
    switch (props.kind) {
    case LayerKind::BrightnessContrast:
        props.brightness = reset ? 0.0f : 0.08f;
        props.contrast = reset ? 0.0f : -0.12f;
        break;
    case LayerKind::Levels:
        props.blackPoint = reset ? 0.0f : 0.08f;
        props.whitePoint = reset ? 1.0f : 0.92f;
        props.gamma = 1;
        break;
    case LayerKind::Curves:
        props.curve = reset ? IdentityToneCurve : ToneCurve{{0, 0}, {.25f, .20f}, {.75f, .80f}, {1, 1}};
        props.channelCurves.fill(IdentityToneCurve);
        break;
    case LayerKind::BlackWhite:
        props.mix = reset ? DefaultChannelMix : std::array{.72f, .24f, .04f};
        break;
    case LayerKind::HueSaturation:
        props.hue = 0;
        props.saturation = reset ? 0.0f : preset == "vivid" ? .30f : -1.0f;
        break;
    default: return false;
    }
    return UpdateLayer(document, id, props, "Adjustment preset");
}

bool UpdateLayer(Document& document, std::uint64_t id, const LayerProperties& props, const char* historyLabel) {
    auto* layer = document.layers.Find(id);
    const auto between = [](float value, float lo, float hi) { return value >= lo && value <= hi; };
    if (!layer || props.kind != layer->props.kind || props.parent != layer->props.parent ||
        props.clipped != layer->props.clipped || props.name.empty() || props.name.size() > 1024 ||
        props.name.find('\0') != std::string::npos || !between(props.opacity, 0, 1) ||
        !ValidTone(props) || props.x < -Document::MaxDimension || props.x > Document::MaxDimension ||
        props.y < -Document::MaxDimension || props.y > Document::MaxDimension ||
        static_cast<unsigned>(props.blend) >= static_cast<unsigned>(BlendMode::Count)) return false;
    auto locked = layer->props;
    locked.locked = props.locked;
    locked.visible = props.visible;
    if (layer->props.locked && locked != props) return false;
    if (!ValidAffine(props.affine) || (props.kind != LayerKind::Raster && props.affine != AffineTransform{}) ||
        (props.kind == LayerKind::Group && (props.x || props.y))) return false;
    if (layer->props == props) return true;
    layer->props = props;
    if (historyLabel) Commit(document, historyLabel);
    else document.layers.Touch();
    return true;
}

bool SetLayerTransform(Document& document, std::uint64_t id, int x, int y, const AffineTransform& transform) {
    const auto* layer = document.layers.Find(id);
    if (!layer || !layer->image || layer->props.locked || !layer->props.visible) return false;
    auto props = layer->props;
    props.x = x;
    props.y = y;
    props.affine = transform;
    return UpdateLayer(document, id, props, "Transform layer");
}

bool SetCanvasCrop(Document& document, Rect bounds) {
    const auto previous = document.layers.CanvasBounds();
    if (!document.layers.SetCanvasBounds(bounds)) return false;
    if (previous != bounds) Commit(document, "Crop canvas");
    return true;
}

bool ResetCanvasCrop(Document& document) {
    return SetCanvasCrop(document, document.layers.SourceBounds());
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

bool CanGroupSelection(const Document& document) {
    const auto& stack = document.layers;
    const auto& selected = stack.MultiSelected();
    const auto* primary = stack.Selected();
    if (!primary || selected.empty() || !stack.HasCapacity(LayerKind::Group)) return false;
    if (const auto* parent = stack.Find(primary->props.parent); parent && parent->props.locked) return false;
    for (const auto id : selected) {
        const auto* layer = stack.Find(id);
        if (!layer || layer->props.locked || layer->props.parent != primary->props.parent ||
            stack.Depth(id) + stack.SubtreeDepth(id) >= LayerStack::MaxGroupDepth) return false;
    }
    return true;
}

bool GroupSelection(Document& document, std::string name) {
    if (!CanGroupSelection(document) || name.size() > 1024 || name.find('\0') != std::string::npos) return false;
    auto& stack = document.layers;
    const auto selected = stack.MultiSelected();
    int top = 0;
    for (const auto id : selected) top = std::max(top, stack.Index(id));
    LayerProperties props{name.empty() ? "Group" : std::move(name)};
    props.kind = LayerKind::Group;
    props.parent = stack.Selected()->props.parent;
    auto* group = stack.Insert(top + 1, std::move(props));
    if (!group) return false;
    for (const auto id : selected) stack.SetParent(id, group->id);
    Commit(document, "Group layers");
    return true;
}

bool Ungroup(Document& document, std::uint64_t id, bool discardEffects) {
    if (ValidateUngroup(document.layers, id, discardEffects) != GroupOperationError::None ||
        !document.layers.Ungroup(id)) return false;
    Commit(document, "Ungroup layers");
    return true;
}

bool Reparent(Document& document, std::uint64_t id, std::uint64_t parent) {
    const auto* layer = document.layers.Find(id);
    if (!layer || layer->props.locked) return false;
    if (const auto* target = document.layers.Find(parent); target && target->props.locked) return false;
    if (layer->props.parent == parent) return true;
    return MoveLayers(document, std::span(&id, 1), {parent, LayerPlacement::Into}) == LayerTreeError::None;
}

bool SetClipping(Document& document, std::uint64_t id, bool clipped) {
    auto& stack = document.layers;
    auto* layer = stack.Find(id);
    if (!layer || layer->props.locked) return false;
    if (clipped) {
        auto* base = stack.At(stack.Sibling(id, -1));
        while (base && base->props.clipped) base = stack.At(stack.Sibling(base->id, -1));
        if (!base || (base->props.kind != LayerKind::Raster && base->props.kind != LayerKind::Group)) return false;
    }
    layer->props.clipped = clipped;
    Commit(document, clipped ? "Clip layer" : "Release clipping");
    return true;
}

bool Duplicate(Document& document, std::uint64_t id) {
    if (!id && document.layers.Selected()) id = document.layers.Selected()->id;
    if (!document.layers.DuplicateSubtree(id)) return false;
    Commit(document, "Duplicate layer tree");
    return true;
}

bool DeleteLayer(Document& document, std::uint64_t id) {
    if (!id && document.layers.Selected()) id = document.layers.Selected()->id;
    if (!document.layers.DeleteSubtree(id)) return false;
    Commit(document, "Delete layer tree");
    return true;
}

LayerTreeError MoveLayers(Document& document, std::span<const std::uint64_t> ids, LayerDrop drop) {
    const auto result = document.layers.MoveSubtrees(ids, drop);
    if (result == LayerTreeError::None) Commit(document, ids.size() > 1 ? "Move layers" : "Move layer");
    return result;
}

bool Reorder(Document& document, std::uint64_t id, int target) {
    const auto& stack = document.layers;
    const auto* layer = stack.Find(id);
    const auto* destination = stack.At(target);
    const auto from = stack.Index(id);
    if (!layer || !destination || from == target || layer->props.parent != destination->props.parent) return false;
    return MoveLayers(document, std::span(&id, 1),
        {destination->id, target > from ? LayerPlacement::Above : LayerPlacement::Below}) == LayerTreeError::None;
}

bool AddMask(Document& document) {
    auto& stack = document.layers;
    auto* layer = stack.Selected();
    if (!layer || layer->props.locked || layer->mask || !stack.HasMaskCapacity()) return false;
    Bytes pixels(std::size_t(stack.Width()) * stack.Height(), document.selection.Empty() ? 255 : 0);
    if (!document.selection.Empty()) {
        const Rect area = AreaOnLayer(document, *layer);
        const auto& props = layer->props;
        const auto map = LayerToCanvas(props.x, props.y, props.affine);
        for (int y = area.y; y < area.y + area.h; ++y) {
            for (int x = area.x; x < area.x + area.w; ++x) {
                const auto [cx, cy] = map.Pixel(x, y);
                pixels[std::size_t(y) * stack.Width() + x] = document.SelectionCoverage(cx, cy);
            }
        }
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
    const auto& props = layer.props;
    const auto canvas = stack.CanvasBounds();
    const auto map = LayerToCanvas(props.x, props.y, props.affine);
    const auto area = Intersect(AreaOnLayer(document, layer),
        CanvasToLayer(props.x, props.y, props.affine).Bounds(canvas));
    if (area.Empty()) return false;
    const int channels = raster.Channels();
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const auto [cx, cy] = map.Pixel(x, y);
            if (cx < canvas.x || cy < canvas.y || cx >= canvas.x + canvas.w || cy >= canvas.y + canvas.h) continue;
            const auto coverage = document.SelectionCoverage(cx, cy);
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
    return static_cast<bool>(PlanGroupRender(document.layers, GroupRenderAction::MergeDown));
}

bool CanMergeVisible(const Document& document) {
    return static_cast<bool>(PlanGroupRender(document.layers, GroupRenderAction::MergeVisible));
}

} // namespace core::commands
