#include "EditorHost.h"
#include "ProtocolArguments.h"
#include "core/DocumentCommands.h"
#include "core/Image.h"
#include <algorithm>

namespace agent {
namespace {
Json RectData(core::Rect area) {
    if (area.Empty()) return nullptr;
    return {{"x", area.x}, {"y", area.y}, {"width", area.w}, {"height", area.h}};
}
} // namespace

using namespace protocol;

Json EditorHost::Describe() const {
    const auto& doc = Document();
    Json layers = Json::array();
    for (int i = 0; i < doc.layers.Count(); ++i) {
        const auto* layer = doc.layers.At(i);
        const auto& p = layer->props;
        Json presets = Json::array();
        for (const auto& preset : core::commands::TonePresets(p.kind)) presets.push_back(preset.id);
        layers.push_back({{"id", layer->id}, {"index", i}, {"name", p.name},
            {"kind", KindId(p.kind)}, {"parent_id", p.parent}, {"clipped", p.clipped},
            {"visible", p.visible}, {"locked", p.locked}, {"opacity", p.opacity}, {"blend", static_cast<int>(p.blend)},
            {"x", p.x}, {"y", p.y}, {"scale_x", p.affine.scaleX}, {"scale_y", p.affine.scaleY},
            {"rotation", p.affine.degrees}, {"pivot_x", p.affine.pivotX}, {"pivot_y", p.affine.pivotY},
            {"brightness", p.brightness}, {"contrast", p.contrast},
            {"black_point", p.blackPoint}, {"white_point", p.whitePoint}, {"gamma", p.gamma}, {"curve_points", p.curve},
            {"curve_channels", {{"red", p.channelCurves[0]}, {"green", p.channelCurves[1]}, {"blue", p.channelCurves[2]}}},
            {"channel_mix", p.mix}, {"hue", p.hue}, {"saturation", p.saturation}, {"tone_presets", presets}, {"has_mask", !!layer->mask}});
        if (p.vectors) layers.back()["vector_shapes"] = p.vectors->size();
    }
    Json history = Json::array();
    for (const auto& entry : doc.history.Entries()) history.push_back(entry.name);
    const auto* selected = doc.layers.Selected();
    return {{"document_id", m_Id}, {"revision", m_Revision}, {"name", doc.Name()},
        {"path", doc.Path().empty() || m_LiveDocument ? "" : core::PathText(doc.Path().lexically_relative(m_Workspace))},
        {"width", doc.layers.Width()}, {"height", doc.layers.Height()}, {"canvas_bounds", RectData(doc.layers.CanvasBounds())}, {"ppi", doc.layers.ResolutionPpi()}, {"dirty", doc.Dirty()},
        {"selection", RectData(doc.selection)}, {"selection_has_coverage", !!doc.selectionPixels}, {"selected_layer_id", selected ? selected->id : 0},
        {"selected_layer_ids", doc.layers.MultiSelected()},
        {"target", doc.layers.EditingMask() ? "mask" : selected && selected->props.vectors ? "vectors" : "pixels"}, {"layers", std::move(layers)},
        {"history", std::move(history)}, {"history_index", doc.history.CurrentIndex()},
        {"can_undo", doc.history.CanUndo()}, {"can_redo", doc.history.CanRedo()}};
}

Result EditorHost::Preview(const Json& args) {
    Fields(args, {"max_side"});
    auto& doc = Document();
    const int limit = args.contains("max_side") ? Int(args.at("max_side"), 64, 768) : 512;
    const auto image = Compositor().ReadPreview(doc.layers, limit);
    Require(!image.pixels.empty(), Compositor().Error().empty() ? "Composite could not be rendered." : std::string(Compositor().Error()), "render_error");
    core::Image preview(image.width, image.height);
    std::copy(image.pixels.begin(), image.pixels.end(), preview.GetPixels());
    auto png = preview.EncodePng();
    Require(!png.empty(), "Preview could not be encoded.");
    return {{{"document_id", m_Id}, {"revision", m_Revision}, {"width", preview.GetWidth()},
        {"height", preview.GetHeight()}, {"mime_type", "image/png"}}, std::move(png)};
}

} // namespace agent
