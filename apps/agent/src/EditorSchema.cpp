#include "EditorHost.h"
#include "core/VectorSvg.h"
#include "core/BrushPath.h"

namespace agent {
namespace {
Json Tool(const char* name, const char* description, Json properties, Json required = Json::array()) {
    return {{"name", name}, {"description", description}, {"inputSchema",
        {{"type", "object"}, {"properties", std::move(properties)}, {"required", std::move(required)},
         {"additionalProperties", false}}}};
}

Json Operation(const char* op, Json properties, Json required) {
    properties["op"] = {{"const", op}, {"type", "string"}};
    required.push_back("op");
    return {{"type", "object"}, {"properties", std::move(properties)}, {"required", std::move(required)},
        {"additionalProperties", false}};
}
}

Json EditorHost::Tools() {
    const Json text{{"type", "string"}};
    const Json boolean{{"type", "boolean"}};
    const Json positive{{"type", "integer"}, {"minimum", 1}};
    const Json integer{{"type", "integer"}};
    const Json unit{{"type", "number"}, {"minimum", 0}, {"maximum", 1}};
    const Json signedUnit{{"type", "number"}, {"minimum", -1}, {"maximum", 1}};
    const Json coordinate{{"type", "number"}, {"minimum", 0}};
    const Json brushPoints{{"type", "array"}, {"minItems", 1}, {"maxItems", 4096},
        {"items", {{"type", "array"}, {"minItems", 2}, {"maxItems", 3}, {"items", coordinate},
            {"prefixItems", Json::array({coordinate, coordinate, unit})}}}};
    const Json layer{{"layer_id", positive}};
    const Json target{{"type", "string"}, {"enum", {"pixels", "mask"}}};
    const Json layerTarget{{"layer_id", positive}, {"target", target}};
    const Json revision{{"document_id", positive}, {"expected_revision", positive}};
    const Json revisionKeys{"document_id", "expected_revision"};
    Json output = revision;
    output["path"] = text;
    output["overwrite"] = boolean;
    Json asyncOutput = output;
    asyncOutput["kind"] = {{"type", "string"}, {"enum", {"save", "export"}}};
    const Json job{{"job_id", positive}};
    Json close = revision;
    close["discard"] = boolean;
    const Json array = {{"type", "array"}, {"minItems", 4}, {"maxItems", 4}};
    Json background = array;
    background["items"] = {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}};
    Json color = array;
    color["items"] = unit;
    const Json curvePoints{{"type", "array"}, {"minItems", 2}, {"maxItems", core::MaxCurvePoints},
        {"items", {{"type", "array"}, {"minItems", 2}, {"maxItems", 2}, {"items", unit}}}};
    const Json channelMix{{"type", "array"}, {"minItems", 3}, {"maxItems", 3}, {"items", unit}};
    const Json ppi{{"type", "integer"}, {"minimum", core::LayerStack::MinPpi}, {"maximum", core::LayerStack::MaxPpi}};
    const Json affineScale{{"oneOf", Json::array({
        {{"type", "number"}, {"minimum", -10}, {"maximum", -0.1}},
        {{"type", "number"}, {"minimum", 0.1}, {"maximum", 10}}
    })}};
    const Json selectionMode{{"type", "string"}, {"enum", {"replace", "add", "subtract", "intersect"}}};
    const Json selectionRadius{{"type", "integer"}, {"minimum", 1}, {"maximum", 128}};
    const Json selectionBox{{"x", integer}, {"y", integer}, {"width", positive}, {"height", positive},
        {"mode", selectionMode}};
    const auto pathLimit = core::commands::BrushPathCoordinateLimit;
    const Json paintPoint{{"type", "array"}, {"minItems", 2}, {"maxItems", 2},
        {"items", {{"type", "number"}, {"minimum", -pathLimit}, {"maximum", pathLimit}}}};
    const Json pathPoints{{"type", "array"}, {"minItems", 4}, {"maxItems", 4}, {"items", paintPoint}};
    const auto span = [](float lo, float hi) { return Json{{"type", "number"}, {"minimum", lo}, {"maximum", hi}}; };
    const Json curve{{"type", "array"}, {"minItems", 4}, {"maxItems", 4}, {"items", unit}};
    const Json dynamics{{"type", "object"}, {"additionalProperties", false}, {"properties", {
        {"size_curve", curve}, {"opacity_curve", curve}, {"flow_curve", curve}, {"pressure_flow", boolean},
        {"taper_start", span(0, 2048)}, {"taper_end", span(0, 2048)}, {"taper_floor", unit},
        {"angle", span(-180, 180)}, {"follow_direction", boolean}, {"jitter_size", unit},
        {"jitter_opacity", unit}, {"jitter_angle", span(0, 180)}, {"grain_scale", span(1, 4096)},
        {"grain_depth", unit}, {"seed", {{"type", "integer"}, {"minimum", 0}, {"maximum", 4294967295ULL}}},
        {"deposit", {{"type", "string"}, {"enum", {"build_up", "even_opacity"}}}}
    }}};
    const Json texture{{"type", "string"}, {"enum", {"solid", "grain", "dry"}}};
    const Json painting{{"layer_id", positive}, {"target", target},
        {"size", {{"type", "number"}, {"minimum", 1}, {"maximum", 500}}},
        {"hardness", unit}, {"opacity", unit}, {"color", color}, {"erase", boolean}, {"flow", unit},
        {"tip_texture", texture}, {"tip_image", text}, {"grain_texture", texture}, {"grain_image", text},
        {"dynamics", dynamics}, {"preset", text}, {"preset_file", text},
        {"pressure_size", boolean}, {"pressure_opacity", boolean},
        {"tip", {{"type", "string"}, {"enum", {"round", "square", "diamond"}}}},
        {"spacing", {{"type", "number"}, {"minimum", core::BrushMinSpacing}, {"maximum", core::BrushMaxSpacing}}}};
    auto strokeProperties = painting;
    strokeProperties["points"] = brushPoints;
    strokeProperties["smoothing"] = unit;
    auto smudgeProperties = strokeProperties;
    smudgeProperties.erase("color");
    smudgeProperties.erase("erase");
    smudgeProperties.erase("tip_texture");
    smudgeProperties.erase("tip_image");
    smudgeProperties["sample"] = {{"type", "string"}, {"enum", {"active_layer", "visible_layers"}}};
    smudgeProperties["strength"] = unit;
    auto pathProperties = painting;
    pathProperties["points"] = pathPoints;
    pathProperties["start_pressure"] = unit;
    pathProperties["end_pressure"] = unit;
    Json edits = Json::array({
        Operation("document.crop_canvas", {{"x", {{"type", "integer"}, {"minimum", 0}}},
            {"y", {{"type", "integer"}, {"minimum", 0}}}, {"width", positive}, {"height", positive}},
            {"x", "y", "width", "height"}),
        Operation("document.reset_canvas_crop", Json::object(), Json::array()),
        Operation("document.set_print_resolution", {{"ppi", ppi}}, {"ppi"}),
        Operation("layer.add", {{"kind", {{"type", "string"}, {"enum", {"raster", "brightness_contrast", "levels", "curves", "black_white", "group", "hue_saturation", "vector"}}}},
            {"name", text}}, {"kind"}),
        Operation("vector.replace", {{"layer_id", positive}, {"svg", {{"type","string"}, {"maxLength", core::MaxSvgBytes}}}}, {"svg"}),
        Operation("layer.update", {{"layer_id", positive}, {"name", text}, {"opacity", unit},
            {"visible", boolean}, {"locked", boolean}, {"blend", {{"type", "integer"}, {"minimum", 0}, {"maximum", 5}}},
            {"x", integer}, {"y", integer}, {"brightness", signedUnit}, {"contrast", signedUnit},
            {"curve_points", curvePoints}, {"channel_mix", channelMix},
            {"curve_channels", {{"type", "object"}, {"properties", {
                {"red", curvePoints}, {"green", curvePoints}, {"blue", curvePoints}}},
                {"additionalProperties", false}, {"minProperties", 1}}},
            {"hue", {{"type", "number"}, {"minimum", -180}, {"maximum", 180}}}, {"saturation", signedUnit},
            {"black_point", unit}, {"white_point", unit}, {"gamma", {{"type", "number"}, {"minimum", 0.1}, {"maximum", 10}}}}, Json::array()),
        Operation("layer.apply_tone_preset", {{"layer_id", positive}, {"preset", {{"type", "string"},
            {"enum", {"reset", "lift", "contrast", "soft_contrast", "red_filter", "desaturate", "vivid"}}}}}, {"preset"}),
        Operation("layer.transform", {{"layer_id", positive}, {"x", integer}, {"y", integer},
            {"scale_x", affineScale}, {"scale_y", affineScale},
            {"rotation", {{"type", "number"}, {"minimum", -180}, {"maximum", 180}}},
            {"pivot_x", {{"type", "number"}, {"minimum", -8192}, {"maximum", 8192}}},
            {"pivot_y", {{"type", "number"}, {"minimum", -8192}, {"maximum", 8192}}}}, Json::array()),
        Operation("layer.select", layerTarget, Json::array()),
        Operation("layer.select_many", {{"layer_ids", {{"type", "array"}, {"minItems", 1},
            {"maxItems", core::LayerStack::LayerLimit}, {"items", positive}}}}, {"layer_ids"}),
        Operation("layer.group", {{"name", text}}, Json::array()),
        Operation("layer.ungroup", {{"layer_id", positive}, {"discard_group_effects", boolean}}, Json::array()),
        Operation("layer.rasterize_group", layer, Json::array()),
        Operation("layer.reparent", {{"layer_id", positive}, {"parent_id", {{"type", "integer"}, {"minimum", 0}}}}, {"parent_id"}),
        Operation("layer.set_clipping", {{"layer_id", positive}, {"clipped", boolean}}, {"clipped"}),
        Operation("layer.move_many", {{"layer_ids", {{"type", "array"}, {"minItems", 1},
            {"maxItems", core::LayerStack::LayerLimit}, {"items", positive}}},
            {"target_id", {{"type", "integer"}, {"minimum", 0}}},
            {"placement", {{"type", "string"}, {"enum", {"above", "below", "into"}}}}}, {"target_id", "placement"}),
        Operation("layer.reorder", {{"layer_id", positive}, {"index", {{"type", "integer"}, {"minimum", 0}}}}, {"index"}),
        Operation("layer.duplicate", layer, Json::array()),
        Operation("layer.delete", layer, Json::array()),
        Operation("layer.merge_down", layer, Json::array()),
        Operation("layer.merge_visible", Json::object(), Json::array()),
        Operation("selection.rectangle", selectionBox, {"x", "y", "width", "height"}),
        Operation("selection.ellipse", selectionBox, {"x", "y", "width", "height"}),
        Operation("selection.invert", Json::object(), Json::array()),
        Operation("selection.expand", {{"radius", selectionRadius}}, {"radius"}),
        Operation("selection.contract", {{"radius", selectionRadius}}, {"radius"}),
        Operation("selection.polygon", {{"points", {{"type", "array"}, {"minItems", 3}, {"maxItems", 4096},
            {"items", {{"type", "array"}, {"minItems", 2}, {"maxItems", 2}, {"items", {{"type", "number"}, {"minimum", 0}}}}}}}, {"mode", selectionMode}}, {"points"}),
        Operation("selection.color_range", {{"color", {{"type", "array"}, {"minItems", 3}, {"maxItems", 3},
            {"items", {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}}}}},
            {"tolerance", {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}}}, {"mode", selectionMode}}, {"color", "tolerance"}),
        Operation("selection.feather", {{"radius", {{"type", "integer"}, {"minimum", 1}, {"maximum", 128}}}}, {"radius"}),
        Operation("selection.clear", Json::object(), Json::array()),
        Operation("selection.all", Json::object(), Json::array()),
        Operation("selection.clear_pixels", layerTarget, Json::array()),
        Operation("mask.add", layer, Json::array()),
        Operation("mask.invert", layer, Json::array()),
        Operation("mask.remove", layer, Json::array()),
        Operation("selection.fill", {{"layer_id", positive}, {"target", target}, {"color", color}}, {"color"}),
        Operation("paint.gradient", {{"layer_id", positive}, {"target", target},
            {"kind", {{"type", "string"}, {"enum", {"linear", "radial"}}}},
            {"start", paintPoint}, {"end", paintPoint}, {"start_color", color}, {"end_color", color}},
            {"kind", "start", "end", "start_color", "end_color"}),
        Operation("brush.path", std::move(pathProperties), {"points"}),
        Operation("brush.smudge", std::move(smudgeProperties), {"points"}),
        Operation("brush.stroke", std::move(strokeProperties), {"points"})
    });
    Json batch = revision;
    batch["label"] = {{"type", "string"}, {"minLength", 1}, {"maxLength", 160}};
    batch["operations"] = {{"type", "array"}, {"minItems", 1}, {"maxItems", 64}, {"items", {{"oneOf", edits}}}};
    auto previewEdit = batch;
    previewEdit["max_side"] = {{"type", "integer"}, {"minimum", 64}, {"maximum", 768}};
    return Json::array({
        Tool("list_brush_presets", "Discover the 12 built-in Brush Studio presets and their recommended operations.", Json::object()),
        Tool("get_editor_contract", "Read the versioned edit, coordinate, approval and error contract without an open document.", Json::object()),
        Tool("open_document", "Open a layered GSP, supported SVG or raster image from a workspace-relative path.", {{"path", text}}, {"path"}),
        Tool("new_document", "Create a raster document with an optional RGBA background in [0,255].",
            {{"name", text}, {"width", positive}, {"height", positive}, {"background", background}, {"ppi", ppi}}, {"name", "width", "height"}),
        Tool("inspect_document", "Read the document revision, layers in bottom-to-top order, selection and history.", Json::object()),
        Tool("edit_document", "Apply ordered operations as one reversible history entry. Omit layer_id to act on the currently selected layer. A new layer becomes selected. Brush points are [x,y] document pixels with an optional third pressure value from 0 to 1; tone values are -1 to 1.", batch,
            {"document_id", "expected_revision", "operations"}),
        Tool("preview_edit", "Return a PNG of proposed edits and roll back the proposal. Use edit_document with the same revision to apply it.", previewEdit,
            {"document_id", "expected_revision", "operations"}),
        Tool("undo_document", "Undo a committed edit group.", revision, revisionKeys),
        Tool("redo_document", "Redo a committed edit group.", revision, revisionKeys),
        Tool("preview_document", "Return a PNG preview of the current composite.", {{"max_side", {{"type", "integer"}, {"minimum", 64}, {"maximum", 768}}}}),
        Tool("inspect_histogram", "Read 256 bins per luminance, red, green and blue channel from the visible nontransparent composite.", Json::object()),
        Tool("sample_pixel", "Read a composite pixel as RGBA bytes at top-left-origin document coordinates.",
            {{"x", integer}, {"y", integer}}, {"x", "y"}),
        Tool("save_document", "Save as a layered .gsp project. Existing output requires overwrite=true.", output,
            {"document_id", "expected_revision", "path"}),
        Tool("export_image", "Export the composite as PNG, JPEG, BMP or TGA. Existing output requires overwrite=true.", output,
            {"document_id", "expected_revision", "path"}),
        Tool("export_vector_svg", "Export the selected vector layer as editable SVG; excludes raster layers.", output,
            {"document_id", "expected_revision", "path"}),
        Tool("start_output_job", "Capture a revision for an asynchronous save or export; poll to start writing.", asyncOutput,
            {"kind", "document_id", "expected_revision", "path"}),
        Tool("output_job_status", "Advance and inspect the retained standalone output job.", job, {"job_id"}),
        Tool("cancel_output_job", "Cancel the retained standalone output job before publication.", job, {"job_id"}),
        Tool("close_document", "Close the current document. Pass discard=true to discard unsaved edits.", close, revisionKeys)
    });
}

} // namespace agent
