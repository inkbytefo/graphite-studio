#include "EditorHost.h"
#include "ProtocolArguments.h"
#include "core/DocumentCommands.h"
#include "core/VectorSvg.h"
#include "core/GroupOperations.h"
#include <limits>

namespace agent {
using namespace protocol;

bool EditorHost::Edit(core::Document& doc, const Json& edit) {
    using core::LayerKind;
    using namespace core::commands;
    const auto operation = String(Field(edit, "op"), 64);
    if (operation == "document.crop_canvas") {
        Fields(edit, {"op", "x", "y", "width", "height"});
        return SetCanvasCrop(doc, {
            Int(Field(edit, "x"), 0, doc.layers.Width() - 1), Int(Field(edit, "y"), 0, doc.layers.Height() - 1),
            Int(Field(edit, "width"), 1, doc.layers.Width()), Int(Field(edit, "height"), 1, doc.layers.Height())});
    }
    if (operation == "document.reset_canvas_crop") {
        Fields(edit, {"op"});
        return ResetCanvasCrop(doc);
    }
    if (operation == "document.set_print_resolution") {
        Fields(edit, {"op", "ppi"});
        return SetPrintResolution(doc, Int(Field(edit, "ppi"), core::LayerStack::MinPpi, core::LayerStack::MaxPpi));
    }
    const auto selectionMode = [&] {
        if (!edit.contains("mode")) return SelectionMode::Replace;
        const auto mode = String(edit.at("mode"), 32);
        if (mode == "replace") return SelectionMode::Replace;
        if (mode == "add") return SelectionMode::Add;
        if (mode == "subtract") return SelectionMode::Subtract;
        if (mode == "intersect") return SelectionMode::Intersect;
        throw std::runtime_error("Unknown selection composition mode.");
    };
    if (operation == "selection.rectangle" || operation == "selection.ellipse") {
        Fields(edit, {"op", "x", "y", "width", "height", "mode"});
        constexpr auto Lo = std::numeric_limits<int>::min(), Hi = std::numeric_limits<int>::max();
        const core::Rect box{Int(Field(edit, "x"), Lo, Hi), Int(Field(edit, "y"), Lo, Hi),
            Int(Field(edit, "width"), 1, Hi), Int(Field(edit, "height"), 1, Hi)};
        const auto mode = selectionMode();
        return operation == "selection.rectangle" ? SelectRectangle(doc, box, mode) : SelectEllipse(doc, box, mode);
    }
    if (operation == "selection.invert") {
        Fields(edit, {"op"});
        return InvertSelection(doc);
    }
    if (operation == "selection.expand" || operation == "selection.contract") {
        Fields(edit, {"op", "radius"});
        const int radius = Int(Field(edit, "radius"), 1, 128);
        return ResizeSelection(doc, operation == "selection.expand" ? radius : -radius);
    }
    if (operation == "selection.polygon") {
        Fields(edit, {"op", "points", "mode"});
        const auto& raw = Field(edit, "points");
        Require(raw.is_array() && raw.size() >= 3 && raw.size() <= 4096, "Use 3 to 4096 polygon points.");
        std::vector<std::array<float, 2>> points;
        points.reserve(raw.size());
        for (const auto& item : raw) {
            Require(item.is_array() && item.size() == 2, "Polygon points must be [x,y].");
            points.push_back({Number(item.at(0), 0, float(doc.layers.Width())),
                Number(item.at(1), 0, float(doc.layers.Height()))});
        }
        return SelectPolygon(doc, points, selectionMode());
    }
    if (operation == "selection.color_range") {
        Fields(edit, {"op", "color", "tolerance", "mode"});
        const auto& values = Field(edit, "color");
        Require(values.is_array() && values.size() == 3, "Use RGB bytes [r,g,b].");
        std::array<unsigned char, 3> color{};
        for (int i = 0; i < 3; ++i) color[i] = static_cast<unsigned char>(Int(values.at(i), 0, 255));
        return SelectColor(doc, Compositor().ReadPixels(doc.layers), color, Int(Field(edit, "tolerance"), 0, 255), selectionMode());
    }
    if (operation == "selection.feather") {
        Fields(edit, {"op", "radius"});
        return FeatherSelection(doc, Int(Field(edit, "radius"), 1, 128));
    }
    if (operation == "selection.clear" || operation == "selection.all") {
        Fields(edit, {"op"});
        return SetSelection(doc, operation == "selection.clear" ? core::Rect{} :
            doc.layers.CanvasBounds());
    }
    if (operation == "layer.merge_visible") {
        Fields(edit, {"op"});
        const auto plan = core::PlanGroupRender(doc.layers, core::GroupRenderAction::MergeVisible);
        Require(bool(plan), core::GroupOperationMessage(plan.error));
        return Compositor().Merge(doc, true);
    }
    if (operation == "layer.add") {
        Fields(edit, {"op", "kind", "name"});
        const auto kind = String(Field(edit, "kind"), 64);
        for (const auto type : {LayerKind::Raster, LayerKind::BrightnessContrast, LayerKind::Levels,
                                LayerKind::Curves, LayerKind::BlackWhite, LayerKind::Group, LayerKind::HueSaturation, LayerKind::Vector}) {
            if (kind == KindId(type))
                return AddLayer(doc, type, edit.contains("name") ? String(edit.at("name"), 1024) : "");
        }
        throw std::runtime_error("Unknown layer kind.");
    }
    auto& stack = doc.layers;
    if (operation == "vector.replace") {
        Fields(edit, {"op", "layer_id", "svg"});
        auto* layer = edit.contains("layer_id") ? stack.Find(Identifier(edit.at("layer_id"))) : stack.Selected();
        Require(layer && layer->props.kind == LayerKind::Vector, "Choose a vector layer.");
        core::SvgVectors svg;
        std::string error;
        const bool parsed=core::ParseVectorSvg(String(Field(edit,"svg"),core::MaxSvgBytes),svg,error);
        Require(parsed,error);
        return SetVectors(doc,layer->id,std::move(svg.artwork),"Replace vector paths");
    }
    if (operation == "layer.select_many") {
        Fields(edit, {"op", "layer_ids"});
        const auto& raw = Field(edit, "layer_ids");
        Require(raw.is_array() && !raw.empty() && raw.size() <= core::LayerStack::LayerLimit,
            "Provide one or more layer identifiers.");
        std::vector<std::uint64_t> ids;
        ids.reserve(raw.size());
        for (const auto& id : raw) ids.push_back(Identifier(id));
        return stack.SelectMany(ids);
    }
    if (operation == "layer.move_many") {
        Fields(edit, {"op", "layer_ids", "target_id", "placement"});
        const auto target = Identifier(Field(edit, "target_id"), true);
        const auto placement = String(Field(edit, "placement"), 16);
        Require(placement == "above" || placement == "below" || placement == "into", "Unknown layer placement.");
        auto ids = stack.MultiSelected();
        if (edit.contains("layer_ids")) {
            const auto& raw = edit.at("layer_ids");
            Require(raw.is_array() && !raw.empty() && raw.size() <= core::LayerStack::LayerLimit,
                "Provide one or more layer identifiers.");
            ids.clear();
            for (const auto& id : raw) ids.push_back(Identifier(id));
        }
        using enum core::LayerPlacement;
        const auto result = MoveLayers(doc, ids, {target, placement == "into" ? Into : placement == "above" ? Above : Below});
        Require(result == core::LayerTreeError::None, core::LayerTreeMessage(result));
        return true;
    }
    if (operation == "layer.group") {
        Fields(edit, {"op", "name"});
        return GroupSelection(doc, edit.contains("name") ? String(edit.at("name"), 1024) : "");
    }
    auto* layer = edit.contains("layer_id") ? stack.Find(Id(edit, "layer_id")) : stack.Selected();
    Require(layer != nullptr, "Layer ID was not found.");
    if (operation == "layer.ungroup") {
        Fields(edit, {"op", "layer_id", "discard_group_effects"});
        const bool discard = edit.contains("discard_group_effects") && edit.at("discard_group_effects").get<bool>();
        const auto error = core::ValidateUngroup(stack, layer->id, discard);
        Require(error == core::GroupOperationError::None, core::GroupOperationMessage(error));
        return Ungroup(doc, layer->id, discard);
    }
    if (operation == "layer.rasterize_group") {
        Fields(edit, {"op", "layer_id"});
        const auto plan = core::PlanGroupRender(stack, core::GroupRenderAction::Rasterize, layer->id);
        Require(bool(plan), core::GroupOperationMessage(plan.error));
        return Compositor().RasterizeGroup(doc, layer->id);
    }
    if (operation == "layer.reparent") {
        Fields(edit, {"op", "layer_id", "parent_id"});
        return Reparent(doc, layer->id, Identifier(Field(edit, "parent_id"), true));
    }
    if (operation == "layer.set_clipping") {
        Fields(edit, {"op", "layer_id", "clipped"});
        return SetClipping(doc, layer->id, Field(edit, "clipped").get<bool>());
    }
    if (operation == "layer.transform") {
        Fields(edit, {"op", "layer_id", "x", "y", "scale_x", "scale_y", "rotation", "pivot_x", "pivot_y"});
        const auto limit = core::Document::MaxDimension;
        auto props = layer->props;
        auto& t = props.affine;
        if (edit.contains("x")) props.x = Int(edit.at("x"), -limit, limit);
        if (edit.contains("y")) props.y = Int(edit.at("y"), -limit, limit);
        if (edit.contains("scale_x")) t.scaleX = Number(edit.at("scale_x"), -10, 10);
        if (edit.contains("scale_y")) t.scaleY = Number(edit.at("scale_y"), -10, 10);
        if (edit.contains("rotation")) t.degrees = Number(edit.at("rotation"), -180, 180);
        if (edit.contains("pivot_x")) t.pivotX = Number(edit.at("pivot_x"), -limit, limit);
        if (edit.contains("pivot_y")) t.pivotY = Number(edit.at("pivot_y"), -limit, limit);
        return SetLayerTransform(doc, layer->id, props.x, props.y, t);
    }
    if (operation == "layer.apply_tone_preset") {
        Fields(edit, {"op", "layer_id", "preset"});
        return SetTonePreset(doc, layer->id, String(Field(edit, "preset"), 64));
    }
    if (operation == "layer.update") {
        Fields(edit, {"op", "layer_id", "name", "opacity", "visible", "locked", "blend", "x", "y",
            "brightness", "contrast", "black_point", "white_point", "gamma", "curve_points", "curve_channels", "channel_mix", "hue", "saturation"});
        auto props = layer->props;
        if (edit.contains("name")) props.name = String(edit.at("name"), 1024);
        if (edit.contains("opacity")) props.opacity = Number(edit.at("opacity"), 0, 1);
        if (edit.contains("visible")) props.visible = edit.at("visible").get<bool>();
        if (edit.contains("locked")) props.locked = edit.at("locked").get<bool>();
        if (edit.contains("blend")) props.blend = static_cast<core::BlendMode>(
            Int(edit.at("blend"), 0, static_cast<int>(core::BlendMode::Count) - 1));
        if (edit.contains("x")) props.x = Int(edit.at("x"), -core::Document::MaxDimension, core::Document::MaxDimension);
        if (edit.contains("y")) props.y = Int(edit.at("y"), -core::Document::MaxDimension, core::Document::MaxDimension);
        if (edit.contains("brightness") || edit.contains("contrast")) {
            Require(props.kind == LayerKind::BrightnessContrast, "Tone parameters require an adjustment layer.");
            if (edit.contains("brightness")) props.brightness = Number(edit.at("brightness"), -1, 1);
            if (edit.contains("contrast")) props.contrast = Number(edit.at("contrast"), -1, 1);
        }
        if (edit.contains("black_point") || edit.contains("white_point") || edit.contains("gamma")) {
            Require(props.kind == LayerKind::Levels, "Black point, white point and gamma require a Levels layer.");
            if (edit.contains("black_point")) props.blackPoint = Number(edit.at("black_point"), 0, 1);
            if (edit.contains("white_point")) props.whitePoint = Number(edit.at("white_point"), 0, 1);
            if (edit.contains("gamma")) props.gamma = Number(edit.at("gamma"), 0.1f, 10);
        }
        if (edit.contains("curve_points") || edit.contains("curve_channels")) {
            Require(props.kind == LayerKind::Curves, "Curve points require a Curves layer.");
            const auto readCurve = [&](const Json& points) {
                Require(points.is_array() && points.size() >= 2 && points.size() <= core::MaxCurvePoints,
                    "Use 2 to 16 ordered curve points.");
                core::ToneCurve curve;
                curve.reserve(points.size());
                for (const auto& point : points) {
                    Require(point.is_array() && point.size() == 2, "Curve points must be [x,y].");
                    curve.push_back({Number(point.at(0), 0, 1), Number(point.at(1), 0, 1)});
                }
                return curve;
            };
            if (edit.contains("curve_points")) props.curve = readCurve(edit.at("curve_points"));
            if (edit.contains("curve_channels")) {
                const auto& channels = edit.at("curve_channels");
                Fields(channels, {"red", "green", "blue"});
                Require(!channels.empty(), "Provide at least one channel.");
                constexpr const char* names[] = {"red", "green", "blue"};
                for (int i = 0; i < 3; ++i)
                    if (channels.contains(names[i])) props.channelCurves[i] = readCurve(channels.at(names[i]));
            }
        }
        if (edit.contains("hue") || edit.contains("saturation")) {
            Require(props.kind == LayerKind::HueSaturation, "Hue and saturation require a Hue / Saturation layer.");
            if (edit.contains("hue")) props.hue = Number(edit.at("hue"), -180, 180);
            if (edit.contains("saturation")) props.saturation = Number(edit.at("saturation"), -1, 1);
        }
        if (edit.contains("channel_mix")) {
            Require(layer->props.kind == LayerKind::BlackWhite, "Channel mix requires a Black & White layer.");
            const auto& weights = edit.at("channel_mix");
            Require(weights.is_array() && weights.size() == 3, "Use three RGB channel weights.");
            for (int i = 0; i < 3; ++i) props.mix[i] = Number(weights.at(i), 0, 1);
        }
        return UpdateLayer(doc, layer->id, props, "Layer properties");
    }
    if (operation == "layer.reorder") {
        Fields(edit, {"op", "layer_id", "index"});
        const auto index = Int(Field(edit, "index"), 0, stack.Count() - 1);
        return index == stack.Index(layer->id) || Reorder(doc, layer->id, index);
    }
    if (operation == "brush.stroke" || operation == "brush.smudge" || operation == "brush.path" || operation == "paint.gradient" ||
        operation == "selection.fill" || operation == "layer.select" || operation == "selection.clear_pixels") {
        return EditPaint(doc, edit, *layer, operation);
    }
    Fields(edit, {"op", "layer_id"});
    if (operation == "layer.duplicate" || operation == "layer.delete") {
        const bool duplicate = operation == "layer.duplicate";
        const auto error = duplicate ? stack.ValidateDuplicate(layer->id) : stack.ValidateDelete(layer->id);
        Require(error == core::LayerTreeError::None, core::LayerTreeMessage(error));
        return duplicate ? Duplicate(doc, layer->id) : DeleteLayer(doc, layer->id);
    }
    stack.Select(layer->id);
    if (operation == "layer.merge_down") {
        const auto plan = core::PlanGroupRender(stack, core::GroupRenderAction::MergeDown, layer->id);
        Require(bool(plan), core::GroupOperationMessage(plan.error));
        return Compositor().Merge(doc, false);
    }
    if (operation == "mask.add") return AddMask(doc);
    if (operation == "mask.invert") return InvertMask(doc);
    if (operation == "mask.remove") return RemoveMask(doc);
    throw std::runtime_error("Unknown edit: " + operation);
}

} // namespace agent
