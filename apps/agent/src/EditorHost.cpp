#include "EditorHost.h"
#include "EditorContract.h"
#include "core/BrushEngine.h"
#include "core/BrushPath.h"
#include "core/BrushLibrary.h"
#include "core/BrushTipTexture.h"
#include "render2d/VisibleSmudge.h"
#include "core/Gradient.h"
#include "core/RasterPaint.h"
#include "core/DocumentCommands.h"
#include "core/GroupOperations.h"
#include "core/Image.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace agent {
namespace {
using core::Document;
using core::LayerKind;

void Require(bool value, const std::string& message, const char* code = "invalid_argument") {
    if (!value) throw ProtocolError(code, message);
}

const Json& Field(const Json& args, const char* key) {
    if (!args.is_object() || !args.contains(key)) throw ProtocolError("invalid_argument", std::string("Missing field: ") + key);
    return args.at(key);
}

int Int(const Json& value, int min, int max) {
    Require(value.is_number_integer(), "Expected an integer.");
    if (value.is_number_unsigned()) {
        Require(value.get<std::uint64_t>() <= static_cast<std::uint64_t>(max), "Integer out of range.");
    }
    const auto number = value.get<std::int64_t>();
    Require(number >= min && number <= max, "Integer out of range.");
    return static_cast<int>(number);
}

std::uint64_t Identifier(const Json& value, bool allowRoot = false) {
    Require(value.is_number_unsigned() || (value.is_number_integer() && value.get<std::int64_t>() >= 0),
        "Expected an integer identifier.");
    const auto id = value.get<std::uint64_t>();
    Require(allowRoot || id > 0, "Expected a positive identifier.");
    return id;
}

std::uint64_t Id(const Json& args, const char* key) {
    return Identifier(Field(args, key));
}

float Number(const Json& value, float min, float max) {
    Require(value.is_number(), "Expected a number.");
    const double number = value.get<double>();
    Require(std::isfinite(number) && number >= min && number <= max, "Number out of range.");
    return static_cast<float>(number);
}

std::string String(const Json& value, std::size_t limit) {
    Require(value.is_string(), "Expected a string.");
    auto text = value.get<std::string>();
    Require(!text.empty() && text.size() <= limit && text.find('\0') == std::string::npos,
        "Invalid string length or NUL character.");
    return text;
}

void Fields(const Json& obj, std::initializer_list<std::string_view> allowed) {
    Require(obj.is_object(), "Expected an object.");
    for (const auto& item : obj.items())
        Require(std::find(allowed.begin(), allowed.end(), item.key()) != allowed.end(), "Unknown field: " + item.key());
}

std::array<float, 4> PaintColor(const Json& color) {
    Require(color.is_array() && color.size() == 4, "Color must be [r,g,b,a].");
    return {Number(color[0], 0, 1), Number(color[1], 0, 1), Number(color[2], 0, 1), Number(color[3], 0, 1)};
}

std::array<float, 2> PaintPoint(const Json& point) {
    constexpr auto limit = core::commands::BrushPathCoordinateLimit;
    Require(point.is_array() && point.size() == 2, "Point must be [x,y].");
    return {Number(point[0], -limit, limit), Number(point[1], -limit, limit)};
}

core::BrushParams PaintBrush(const Json& edit, core::BrushParams brush) {
    if (edit.contains("size")) brush.size = Number(edit.at("size"), 1, 500);
    if (edit.contains("hardness")) brush.hardness = Number(edit.at("hardness"), 0, 1);
    if (edit.contains("opacity")) brush.opacity = Number(edit.at("opacity"), 0, 1);
    if (edit.contains("erase")) brush.erase = edit.at("erase").get<bool>();
    if (edit.contains("pressure_size")) brush.pressureSize = edit.at("pressure_size").get<bool>();
    if (edit.contains("pressure_opacity")) brush.pressureOpacity = edit.at("pressure_opacity").get<bool>();
    if (edit.contains("flow")) brush.flow = Number(edit.at("flow"), 0, 1);
    if (edit.contains("spacing")) brush.spacing = Number(edit.at("spacing"), core::BrushMinSpacing, core::BrushMaxSpacing);
    if (edit.contains("smoothing")) brush.smoothing = Number(edit.at("smoothing"), 0, 1);
    if (edit.contains("tip")) {
        const auto tip = String(edit.at("tip"), 16);
        if (tip == "round") brush.tip = core::BrushTip::Round;
        else if (tip == "square") brush.tip = core::BrushTip::Square;
        else if (tip == "diamond") brush.tip = core::BrushTip::Diamond;
        else Require(false, "Unknown brush tip.");
    }
    if (edit.contains("color")) brush.color = PaintColor(edit.at("color"));
    return brush;
}

void ReadDynamics(core::BrushDynamics& out, const Json& values) {
    Fields(values, {"size_curve", "opacity_curve", "flow_curve", "pressure_flow", "taper_start", "taper_end",
        "taper_floor", "angle", "follow_direction", "jitter_size", "jitter_opacity", "jitter_angle", "seed",
        "grain_scale", "grain_depth", "deposit"});
    const auto curve = [&](const char* key, core::PressureCurve& dest) {
        if (!values.contains(key)) return;
        const auto& points = values.at(key);
        Require(points.is_array() && points.size() == dest.size(), "A pressure curve needs four response values.");
        for (std::size_t i = 0; i < dest.size(); ++i) dest[i] = Number(points[i], 0, 1);
    };
    curve("size_curve", out.sizeCurve);
    curve("opacity_curve", out.opacityCurve);
    curve("flow_curve", out.flowCurve);
    if (values.contains("flow_curve")) out.pressureFlow = true;
    if (values.contains("pressure_flow")) {
        Require(values.at("pressure_flow").is_boolean(), "pressure_flow must be a boolean.");
        out.pressureFlow = values.at("pressure_flow").get<bool>();
    }
    if (values.contains("follow_direction")) {
        Require(values.at("follow_direction").is_boolean(), "follow_direction must be a boolean.");
        out.followDirection = values.at("follow_direction").get<bool>();
    }
    const auto number = [&](const char* key, float& field, float min, float max) {
        if (values.contains(key)) field = Number(values.at(key), min, max);
    };
    number("taper_start", out.taperStart, 0, 2048);
    number("taper_end", out.taperEnd, 0, 2048);
    number("taper_floor", out.taperFloor, 0, 1);
    number("angle", out.angle, -180, 180);
    number("jitter_size", out.jitterSize, 0, 1);
    number("jitter_opacity", out.jitterOpacity, 0, 1);
    number("jitter_angle", out.jitterAngle, 0, 180);
    number("grain_scale", out.grainScale, 1, 4096);
    number("grain_depth", out.grainDepth, 0, 1);
    if (values.contains("seed")) {
        const auto seed = Identifier(values.at("seed"), true);
        Require(seed <= std::numeric_limits<std::uint32_t>::max(), "Seed must be an unsigned 32-bit integer.");
        out.seed = static_cast<std::uint32_t>(seed);
    }
    if (values.contains("deposit")) {
        const auto type = String(values.at("deposit"), 20);
        Require(type == "build_up" || type == "even_opacity", "Unknown paint deposition mode.");
        out.deposit = type == "build_up" ? core::BrushDeposit::BuildUp : core::BrushDeposit::EvenOpacity;
    }
}

void CheckWritable(const std::filesystem::path& path, bool overwrite) {
    Require(overwrite || !std::filesystem::exists(path), "Target exists. Set overwrite=true to replace it.");
}

std::array<unsigned char, 4> Background(const Json& args) {
    if (!args.contains("background")) return {255, 255, 255, 255};
    const auto& raw = Field(args, "background");
    Require(raw.is_array() && raw.size() == 4, "Background must be [r,g,b,a].");
    std::array<unsigned char, 4> color{};
    for (int i = 0; i < 4; ++i) color[i] = static_cast<unsigned char>(Int(raw[i], 0, 255));
    return color;
}

const char* KindId(LayerKind kind) {
    switch (kind) {
    case LayerKind::Raster: return "raster";
    case LayerKind::BrightnessContrast: return "brightness_contrast";
    case LayerKind::Levels: return "levels";
    case LayerKind::Curves: return "curves";
    case LayerKind::BlackWhite: return "black_white";
    case LayerKind::Group: return "group";
    case LayerKind::HueSaturation: return "hue_saturation";
    }
    throw std::runtime_error("Unknown layer kind.");
}

Json RectData(core::Rect area) {
    if (area.Empty()) return nullptr;
    return {{"x", area.x}, {"y", area.y}, {"width", area.w}, {"height", area.h}};
}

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

EditorHost::EditorHost(std::filesystem::path workspace) : m_Workspace(std::filesystem::canonical(workspace)) {
    Require(std::filesystem::is_directory(m_Workspace), "Workspace must be an existing directory.");
}

EditorHost::EditorHost(core::Document& document, render2d::Compositor& compositor, std::uint64_t id, std::uint64_t revision)
    : m_LiveDocument(&document), m_LiveCompositor(&compositor), m_Id(id), m_Revision(revision) {}

render2d::Compositor& EditorHost::Compositor() {
    return m_LiveCompositor ? *m_LiveCompositor : m_Graphics.Get();
}

std::filesystem::path EditorHost::Resolve(const Json& args, bool input) const {
    const auto relative = core::PathFromText(String(Field(args, "path"), 4096));
    Require(relative.is_relative() && !relative.has_root_name(), "Use a workspace-relative path.");
    const auto path = std::filesystem::weakly_canonical(m_Workspace / relative);
    const auto scoped = path.lexically_relative(m_Workspace);
    Require(!scoped.empty() && scoped != "." && *scoped.begin() != "..", "Path is outside the workspace.");
    if (input) Require(std::filesystem::is_regular_file(path), "Input must be an existing regular file.");
    else {
        Require(std::filesystem::is_directory(path.parent_path()), "Output directory does not exist.");
        Require(!std::filesystem::exists(path) || std::filesystem::is_regular_file(path), "Output must be a regular file.");
    }
    return path;
}

core::Document& EditorHost::Document() const {
    if (m_LiveDocument) return *m_LiveDocument;
    Require(m_Document != nullptr, "No document is open.", "no_document");
    return *m_Document;
}

core::Document& EditorHost::RequireRevision(const Json& args) const {
    auto& doc = Document();
    Require(m_Id == Id(args, "document_id") && m_Revision == Id(args, "expected_revision"),
        "Revision conflict. Inspect the document before retrying.", "revision_conflict");
    return doc;
}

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
    }
    Json history = Json::array();
    for (const auto& entry : doc.history.Entries()) history.push_back(entry.name);
    const auto* selected = doc.layers.Selected();
    return {{"document_id", m_Id}, {"revision", m_Revision}, {"name", doc.Name()},
        {"path", doc.Path().empty() || m_LiveDocument ? "" : core::PathText(doc.Path().lexically_relative(m_Workspace))},
        {"width", doc.layers.Width()}, {"height", doc.layers.Height()}, {"canvas_bounds", RectData(doc.layers.CanvasBounds())}, {"ppi", doc.layers.ResolutionPpi()}, {"dirty", doc.Dirty()},
        {"selection", RectData(doc.selection)}, {"selection_has_coverage", !!doc.selectionPixels}, {"selected_layer_id", selected ? selected->id : 0},
        {"selected_layer_ids", doc.layers.MultiSelected()},
        {"target", doc.layers.EditingMask() ? "mask" : "pixels"}, {"layers", std::move(layers)},
        {"history", std::move(history)}, {"history_index", doc.history.CurrentIndex()},
        {"can_undo", doc.history.CanUndo()}, {"can_redo", doc.history.CanRedo()}};
}

void EditorHost::Replace(std::unique_ptr<core::Document> document) {
    m_Graphics.Invalidate();
    m_Document = std::move(document);
    ++m_Id;
    ++m_Revision;
}

bool EditorHost::Edit(core::Document& doc, const Json& edit) {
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
                                LayerKind::Curves, LayerKind::BlackWhite, LayerKind::Group, LayerKind::HueSaturation}) {
            if (kind == KindId(type))
                return AddLayer(doc, type, edit.contains("name") ? String(edit.at("name"), 1024) : "");
        }
        throw std::runtime_error("Unknown layer kind.");
    }
    auto& stack = doc.layers;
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
        const auto limit = Document::MaxDimension;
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
        if (edit.contains("x")) props.x = Int(edit.at("x"), -Document::MaxDimension, Document::MaxDimension);
        if (edit.contains("y")) props.y = Int(edit.at("y"), -Document::MaxDimension, Document::MaxDimension);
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
        const auto target = edit.contains("target") ? String(edit.at("target"), 16) :
            stack.EditingMask() && stack.Selected() == layer ? "mask" : "pixels";
        Require(target == "pixels" || target == "mask", "Unknown layer target.");
        Require(target != "mask" || layer->mask, "Layer does not have a mask.");
        stack.Select(layer->id, target == "mask");
        if (operation == "layer.select") {
            Fields(edit, {"op", "layer_id", "target"});
            return true;
        }
        if (operation == "selection.clear_pixels") {
            Fields(edit, {"op", "layer_id", "target"});
            return ClearSelectionPixels(doc);
        }
        if (operation == "selection.fill") {
            Fields(edit, {"op", "layer_id", "target", "color"});
            Require(!doc.selection.Empty(), "Fill requires a selection.");
            return FillSelection(doc, PaintColor(Field(edit, "color")));
        }
        if (operation == "paint.gradient") {
            Fields(edit, {"op", "layer_id", "target", "kind", "start", "end", "start_color", "end_color"});
            const auto kind = String(Field(edit, "kind"), 16);
            Require(kind == "linear" || kind == "radial", "Use a linear or radial gradient.");
            const auto start = PaintPoint(Field(edit, "start")), end = PaintPoint(Field(edit, "end"));
            const Gradient gradient{kind == "linear" ? GradientKind::Linear : GradientKind::Radial,
                start[0], start[1], end[0], end[1],
                PaintColor(Field(edit, "start_color")), PaintColor(Field(edit, "end_color"))};
            Require(ValidGradient(gradient), "Gradient needs distinct endpoints and valid colors.");
            return ApplyGradient(doc, gradient);
        }
        bool sampleVisible = false;
        const auto readStudioBrush = [&] {
            core::BrushParams base;
            Require(!(edit.contains("preset") && edit.contains("preset_file")),
                "Use either a built-in preset ID or a preset file.");
            const auto assign = [&](const core::BrushDefinition& def) {
                if (def.params.smudge) Require(operation == "brush.smudge", "Use brush.smudge for a Smudge preset.");
                base = def.params;
                base.smudgeSource.reset();
                sampleVisible = def.smudgeVisible;
            };
            if (edit.contains("preset")) {
                const auto id = String(edit.at("preset"), 80);
                const auto* preset = core::FindBuiltinBrush(id);
                Require(preset != nullptr, "Unknown built-in brush preset: " + id);
                assign(*preset);
            }
            if (edit.contains("preset_file")) {
                Require(!m_Workspace.empty(), "Custom preset paths are only available in a standalone workspace.");
                std::string error;
                const auto file = Resolve(Json{{"path", edit.at("preset_file")}}, true);
                const auto preset = core::LoadBrush(file, error);
                Require(preset.has_value(), error, "io_error");
                assign(*preset);
            }
            auto brush = PaintBrush(edit, std::move(base));
            if (edit.contains("dynamics")) ReadDynamics(brush.dynamics, edit.at("dynamics"));
            const auto texture = [&](const char* builtIn, const char* path,
                    std::shared_ptr<const core::BrushTipTexture>& destination) {
                Require(!(edit.contains(builtIn) && edit.contains(path)), "Choose a built-in texture or a custom image, not both.");
                if (edit.contains(builtIn)) {
                    const auto kind = String(edit.at(builtIn), 16);
                    Require(kind == "solid" || kind == "grain" || kind == "dry", "Unknown brush texture.");
                    destination = kind == "solid" ? nullptr : core::BuiltInBrushTipTexture(
                        kind == "grain" ? core::BrushTexturePreset::Grain : core::BrushTexturePreset::Dry);
                } else if (edit.contains(path)) {
                    Require(!m_Workspace.empty(), "Custom texture paths are only available in a standalone workspace.");
                    std::string error;
                    const auto file = Resolve(Json{{"path", edit.at(path)}}, true);
                    destination = core::LoadBrushTipTexture(file, error);
                    Require(bool(destination), error, "io_error");
                }
            };
            texture("tip_texture", "tip_image", brush.tipTexture);
            texture("grain_texture", "grain_image", brush.dynamics.grainTexture);
            return brush;
        };
        if (operation == "brush.path") {
            Fields(edit, {"op", "layer_id", "target", "points", "size", "hardness", "opacity", "color", "erase",
                "tip", "flow", "spacing", "pressure_size", "pressure_opacity", "start_pressure", "end_pressure", "tip_texture", "tip_image", "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
            BrushPath path;
            const auto& points = Field(edit, "points");
            Require(points.is_array() && points.size() == path.points.size(),
                "A cubic brush path needs four points: start, control 1, control 2, end.");
            for (std::size_t i = 0; i < path.points.size(); ++i) path.points[i] = PaintPoint(points[i]);
            if (edit.contains("start_pressure")) path.startPressure = Number(edit.at("start_pressure"), 0, 1);
            if (edit.contains("end_pressure")) path.endPressure = Number(edit.at("end_pressure"), 0, 1);
            auto brush = readStudioBrush();
            return ApplyBrushPath(doc, path, brush);
        }
        const bool smudge = operation == "brush.smudge";
        if (smudge) {
            Fields(edit, {"op", "layer_id", "target", "points", "strength", "sample", "size", "hardness", "opacity",
                "tip", "flow", "spacing", "smoothing", "pressure_size", "pressure_opacity",
                "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
        } else {
            Fields(edit, {"op", "layer_id", "target", "points", "size", "hardness", "opacity", "color", "erase",
                "tip", "flow", "spacing", "smoothing", "pressure_size", "pressure_opacity", "tip_texture", "tip_image", "dynamics", "preset", "preset_file", "grain_texture", "grain_image"});
        }
        auto brush = readStudioBrush();
        brush.smudge = smudge;
        if (smudge && edit.contains("strength")) brush.smudgeStrength = Number(edit.at("strength"), 0, 1);
        const auto& points = Field(edit, "points");
        Require(points.is_array() && !points.empty() && points.size() <= 4096, "Use 1 to 4096 brush points.");
        std::vector<std::array<float, 3>> positions;
        positions.reserve(points.size());
        float distance = 0;
        const auto mapped = core::CanvasToLayer(layer->props.x, layer->props.y, layer->props.affine);
        for (const auto& p : points) {
            Require(p.is_array() && (p.size() == 2 || p.size() == 3), "Brush points must be [x,y] or [x,y,pressure].");
            const std::array<float, 3> pos{Number(p[0], 0, static_cast<float>(stack.Width())),
                Number(p[1], 0, static_cast<float>(stack.Height())), p.size() == 3 ? Number(p[2], 0, 1) : 1.0f};
            if (!positions.empty()) {
                const auto a = mapped.Map(pos[0], pos[1]);
                const auto b = mapped.Map(positions.back()[0], positions.back()[1]);
                distance += std::hypot(a[0] - b[0], a[1] - b[1]);
            }
            positions.push_back(pos);
        }
        // Bound the extra work of spacing below the legacy twelve-percent interval.
        const auto spacingCost = std::max(1.0f, core::BrushDefaultSpacing / brush.spacing);
        Require(distance * brush.size * spacingCost <= (smudge ? 4'000'000.0f : 20'000'000.0f),
            "Stroke is too large. Split it into shorter strokes.");
        if (smudge && edit.contains("sample")) {
            const auto mode = String(edit.at("sample"), 24);
            Require(mode == "active_layer" || mode == "visible_layers", "Unknown smudge sample source.");
            sampleVisible = mode == "visible_layers";
        }
        if (smudge && sampleVisible) {
            Require(target != "mask", "Visible-layer sampling is not available when editing a mask.");
            Require(CanPaint(doc), "Select an editable raster layer for visible-layer sampling.");
            brush.smudgeSource = render2d::CaptureVisibleSmudge(Compositor(), stack);
            Require(bool(brush.smudgeSource), "Could not capture visible layers (limit 16 Mi-pixels).", "render_error");
        }
        core::BrushEngine engine;
        if (!engine.Begin(doc, brush, positions[0][0], positions[0][1], positions[0][2])) return false;
        for (size_t i = 1; i < positions.size(); ++i)
            engine.Continue(positions[i][0], positions[i][1], positions[i][2]);
        engine.End();
        return true;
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

Result EditorHost::DescribeOutputJob(OutputJobs::Job& job) {
    const auto& request = job.request;
    const bool save = request.kind == OutputKind::Save;
    const bool sameDocument = m_Document && m_Id == request.document;
    if (save && sameDocument && !job.saveRecorded && job.status == OutputStatus::Completed) {
        m_Document->RecordSnapshotSave(request.path, job.saveRevision);
        job.saveRecorded = true;
    }
    Json result{{"job_id", job.id}, {"kind", save ? "save" : "export"}, {"status", job.StateName()},
        {"progress_percent", job.progress->percent.load()}, {"document_id", request.document},
        {"source_revision", request.revision}, {"path", core::PathText(request.path.lexically_relative(m_Workspace))}};
    if (sameDocument) result["dirty"] = m_Document->Dirty();
    if (!job.error.empty()) {
        result["error"] = job.error;
        result["error_code"] = job.errorCode;
    }
    return {std::move(result), {}};
}

Result EditorHost::Call(const std::string& tool, const Json& args) {
    Require(args.is_object(), "Tool arguments must be an object.");
    if (tool == "get_editor_contract") {
        Fields(args, {});
        return {EditorContract(m_LiveDocument != nullptr), {}};
    }
    if (tool == "list_brush_presets") {
        Fields(args, {});
        return {BrushCatalog(), {}};
    }
    const bool review = tool == "preview_edit" || tool == "edit_document";
    const bool outputJob = tool == "start_output_job" || tool == "output_job_status" || tool == "cancel_output_job";
    if (m_LiveDocument)
        Require(IsInspectionTool(tool) || review, "Tool is unavailable in a live document.", "unsupported_tool");
    else if (!IsInspectionTool(tool) && !review && !outputJob &&
        tool != "open_document" && tool != "new_document" && tool != "close_document" &&
        tool != "undo_document" && tool != "redo_document" && tool != "save_document" && tool != "export_image")
        throw ProtocolError("unknown_tool", "Unknown tool: " + tool);
    if (outputJob) {
        if (tool == "start_output_job") {
            Fields(args, {"kind", "path", "overwrite", "document_id", "expected_revision"});
            auto& doc = RequireRevision(args);
            Require(!m_OutputJobs.Active(), "An output job is already active. Poll or cancel it first.", "editor_busy");
            const auto kind = String(Field(args, "kind"), 16);
            Require(kind == "save" || kind == "export", "Output job kind must be save or export.");
            const auto path = Resolve(args, false);
            const bool overwrite = args.value("overwrite", false);
            CheckWritable(path, overwrite);
            const bool save = kind == "save";
            return DescribeOutputJob(m_OutputJobs.Start({save ? OutputKind::Save : OutputKind::Export, m_Workspace,
                path, m_Id, m_Revision, overwrite}, doc, save ? nullptr : &Compositor()));
        }
        Fields(args, {"job_id"});
        const auto id = Id(args, "job_id");
        auto* compositor = m_OutputJobs.NeedsGpu(id) ? &Compositor() : nullptr;
        return DescribeOutputJob(tool == "output_job_status" ? m_OutputJobs.Poll(id, compositor) :
            m_OutputJobs.Cancel(id, compositor));
    }
    if (tool == "inspect_document") {
        Fields(args, {});
        return {Describe(), {}};
    }
    if (tool == "preview_document") return Preview(args);
    if (tool == "inspect_histogram") {
        Fields(args, {});
        const auto histogram = Compositor().HistogramRgb(Document().layers);
        return {{{"document_id", m_Id}, {"revision", m_Revision}, {"bins", histogram.luminance},
            {"red", histogram.red}, {"green", histogram.green}, {"blue", histogram.blue}}, {}};
    }
    if (tool == "sample_pixel") {
        Fields(args, {"x", "y"});
        const auto& stack = Document().layers;
        const int x = Int(Field(args, "x"), 0, stack.Width() - 1);
        const int y = Int(Field(args, "y"), 0, stack.Height() - 1);
        const auto color = Compositor().Sample(stack, x, y);
        Require(color.has_value(), "Composite pixel could not be read.");
        return {{{"document_id", m_Id}, {"revision", m_Revision}, {"rgba", *color}}, {}};
    }
    if (tool == "open_document" || tool == "new_document") {
        Require(!m_Document || !m_Document->Dirty(), "Save or close the current document first.");
        std::unique_ptr<core::Document> doc;
        if (tool == "open_document") {
            Fields(args, {"path"});
            std::string error;
            doc = core::Document::Open(Resolve(args, true), error);
            Require(bool(doc), error);
        } else {
            Fields(args, {"name", "width", "height", "background", "ppi"});
            doc = core::Document::Create(String(Field(args, "name"), 1024),
                Int(Field(args, "width"), 1, Document::MaxDimension),
                Int(Field(args, "height"), 1, Document::MaxDimension), Background(args),
                args.contains("ppi") ? Int(args.at("ppi"), core::LayerStack::MinPpi, core::LayerStack::MaxPpi) : core::LayerStack::DefaultPpi);
            Require(bool(doc), "Invalid document dimensions.");
        }
        Replace(std::move(doc));
        return {Describe(), {}};
    }
    auto& doc = RequireRevision(args);
    if (tool == "close_document") {
        Fields(args, {"document_id", "expected_revision", "discard"});
        Require(!doc.Dirty() || args.value("discard", false), "Unsaved changes. Save or set discard=true.", "unsaved_changes");
        Replace(nullptr);
        return {{{"closed", true}}, {}};
    }
    if (tool == "edit_document" || tool == "preview_edit") {
        const bool preview = tool == "preview_edit";
        if (preview) Fields(args, {"document_id", "expected_revision", "label", "operations", "max_side"});
        else Fields(args, {"document_id", "expected_revision", "label", "operations"});
        const auto& operations = Field(args, "operations");
        Require(operations.is_array() && !operations.empty() && operations.size() <= 64, "Use 1 to 64 operations.");
        const auto label = args.contains("label") ? String(args.at("label"), 160) : "Agent edit";
        Result draft;
        core::commands::RunBatch(doc, label, [&] {
            for (size_t index = 0; index < operations.size(); ++index) {
                try {
                    Require(Edit(doc, operations[index]), "Edit is not valid for the current layer or selection.");
                } catch (const std::exception& error) {
                    throw ProtocolError("invalid_edit", "Operation " + std::to_string(index + 1) + ": " + error.what(), index + 1);
                }
            }
            if (preview) {
                draft = Preview(args.contains("max_side") ? Json{{"max_side", args.at("max_side")}} : Json::object());
                draft.data["draft"] = true;
            }
            return !preview;
        });
        if (preview) return draft;
        ++m_Revision;
        return {Describe(), {}};
    }
    if (tool == "undo_document" || tool == "redo_document") {
        Fields(args, {"document_id", "expected_revision"});
        const bool changed = tool == "undo_document" ? doc.history.Undo(doc.layers) : doc.history.Redo(doc.layers);
        Require(changed, "No history state in that direction.", "nothing_to_undo");
        ++m_Revision;
        return {Describe(), {}};
    }
    if (tool == "save_document" || tool == "export_image") {
        Require(!m_OutputJobs.Active(), "An output job is already active. Poll or cancel it first.", "editor_busy");
        Fields(args, {"document_id", "expected_revision", "path", "overwrite"});
        const auto path = Resolve(args, false);
        const bool overwrite = args.value("overwrite", false);
        CheckWritable(path, overwrite);
        if (tool == "save_document") {
            std::string error;
            const bool saved = doc.Save(path, error, overwrite);
            Require(saved, error, "io_error");
        } else {
            if (!Compositor().Export(doc.layers, path, overwrite))
                Require(false, Compositor().Error().empty() ? "Export failed. Use PNG, JPEG, BMP or TGA." : std::string(Compositor().Error()));
        }
        return {{{"path", core::PathText(path.lexically_relative(m_Workspace))}, {"document_id", m_Id},
            {"revision", m_Revision}, {"dirty", doc.Dirty()}}, {}};
    }
    throw ProtocolError("unknown_tool", "Unknown tool: " + tool);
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
        Operation("layer.add", {{"kind", {{"type", "string"}, {"enum", {"raster", "brightness_contrast", "levels", "curves", "black_white", "group", "hue_saturation"}}}},
            {"name", text}}, {"kind"}),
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
        Tool("open_document", "Open a layered GSP or raster image from a workspace-relative path.", {{"path", text}}, {"path"}),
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
        Tool("start_output_job", "Capture a revision for an asynchronous save or export; poll to start writing.", asyncOutput,
            {"kind", "document_id", "expected_revision", "path"}),
        Tool("output_job_status", "Advance and inspect the retained standalone output job.", job, {"job_id"}),
        Tool("cancel_output_job", "Cancel the retained standalone output job before publication.", job, {"job_id"}),
        Tool("close_document", "Close the current document. Pass discard=true to discard unsaved edits.", close, revisionKeys)
    });
}

std::string Base64(const core::Bytes& bytes) {
    constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const unsigned a = bytes[i];
        const unsigned b = i + 1 < bytes.size() ? bytes[i + 1] : 0;
        const unsigned c = i + 2 < bytes.size() ? bytes[i + 2] : 0;
        result.push_back(Alphabet[a >> 2]);
        result.push_back(Alphabet[((a & 3) << 4) | (b >> 4)]);
        result.push_back(i + 1 < bytes.size() ? Alphabet[((b & 15) << 2) | (c >> 6)] : '=');
        result.push_back(i + 2 < bytes.size() ? Alphabet[c & 63] : '=');
    }
    return result;
}
} // namespace agent
