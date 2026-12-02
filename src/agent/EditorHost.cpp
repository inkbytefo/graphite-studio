#include "EditorHost.h"
#include "core/BrushEngine.h"
#include "core/DocumentCommands.h"
#include "core/Image.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace agent {
namespace {
using core::Document;
using core::LayerKind;

void Require(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

const Json& Field(const Json& args, const char* key) {
    if (!args.is_object() || !args.contains(key)) throw std::runtime_error(std::string("Missing field: ") + key);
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

std::uint64_t Id(const Json& args, const char* key) {
    const auto& value = Field(args, key);
    Require(value.is_number_unsigned() || (value.is_number_integer() && value.get<std::int64_t>() > 0),
        std::string("Expected a positive identifier: ") + key);
    const auto id = value.get<std::uint64_t>();
    Require(id > 0, std::string("Expected a positive identifier: ") + key);
    return id;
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
    Require(m_Document != nullptr, "No document is open.");
    return *m_Document;
}

core::Document& EditorHost::RequireRevision(const Json& args) const {
    auto& doc = Document();
    Require(m_Id == Id(args, "document_id") && m_Revision == Id(args, "expected_revision"),
        "Revision conflict. Inspect the document before retrying.");
    return doc;
}

Json EditorHost::Describe() const {
    const auto& doc = Document();
    Json layers = Json::array();
    for (int i = 0; i < doc.layers.Count(); ++i) {
        const auto* layer = doc.layers.At(i);
        const auto& p = layer->props;
        layers.push_back({{"id", layer->id}, {"index", i}, {"name", p.name},
            {"kind", p.kind == LayerKind::Raster ? "raster" : p.kind == LayerKind::Levels ? "levels" : "brightness_contrast"},
            {"visible", p.visible}, {"locked", p.locked}, {"opacity", p.opacity}, {"blend", static_cast<int>(p.blend)},
            {"x", p.x}, {"y", p.y}, {"brightness", p.brightness}, {"contrast", p.contrast},
            {"black_point", p.blackPoint}, {"white_point", p.whitePoint}, {"gamma", p.gamma}, {"has_mask", !!layer->mask}});
    }
    Json history = Json::array();
    for (const auto& entry : doc.history.Entries()) history.push_back(entry.name);
    const auto* selected = doc.layers.Selected();
    return {{"document_id", m_Id}, {"revision", m_Revision}, {"name", doc.Name()},
        {"path", doc.Path().empty() ? "" : core::PathText(doc.Path().lexically_relative(m_Workspace))},
        {"width", doc.layers.Width()}, {"height", doc.layers.Height()}, {"dirty", doc.Dirty()},
        {"selection", RectData(doc.selection)}, {"selected_layer_id", selected ? selected->id : 0},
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
    if (operation == "selection.rectangle") {
        Fields(edit, {"op", "x", "y", "width", "height"});
        constexpr auto Lo = std::numeric_limits<int>::min(), Hi = std::numeric_limits<int>::max();
        return SetSelection(doc, {Int(Field(edit, "x"), Lo, Hi), Int(Field(edit, "y"), Lo, Hi),
            Int(Field(edit, "width"), 1, Hi), Int(Field(edit, "height"), 1, Hi)});
    }
    if (operation == "selection.clear" || operation == "selection.all") {
        Fields(edit, {"op"});
        return SetSelection(doc, operation == "selection.clear" ? core::Rect{} :
            core::Rect{0, 0, doc.layers.Width(), doc.layers.Height()});
    }
    if (operation == "layer.merge_visible") {
        Fields(edit, {"op"});
        return m_Graphics.Get().Merge(doc, true);
    }
    if (operation == "layer.add") {
        Fields(edit, {"op", "kind", "name"});
        const auto kind = String(Field(edit, "kind"), 64);
        Require(kind == "raster" || kind == "levels" || kind == "brightness_contrast", "Unknown layer kind.");
        return AddLayer(doc, kind == "raster" ? LayerKind::Raster : kind == "levels" ? LayerKind::Levels : LayerKind::BrightnessContrast,
            edit.contains("name") ? String(edit.at("name"), 1024) : "");
    }
    auto& stack = doc.layers;
    auto* layer = edit.contains("layer_id") ? stack.Find(Id(edit, "layer_id")) : stack.Selected();
    Require(layer != nullptr, "Layer ID was not found.");
    if (operation == "layer.update") {
        Fields(edit, {"op", "layer_id", "name", "opacity", "visible", "locked", "blend", "x", "y",
            "brightness", "contrast", "black_point", "white_point", "gamma"});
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
        return UpdateLayer(doc, layer->id, props, "Layer properties");
    }
    if (operation == "layer.reorder") {
        Fields(edit, {"op", "layer_id", "index"});
        const auto index = Int(Field(edit, "index"), 0, stack.Count() - 1);
        return index == stack.Index(layer->id) || Reorder(doc, layer->id, index);
    }
    if (operation == "brush.stroke" || operation == "layer.select" || operation == "selection.clear_pixels") {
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
        Fields(edit, {"op", "layer_id", "target", "points", "size", "hardness", "opacity", "color", "erase"});
        core::BrushParams brush;
        if (edit.contains("size")) brush.size = Number(edit.at("size"), 1, 500);
        if (edit.contains("hardness")) brush.hardness = Number(edit.at("hardness"), 0, 1);
        if (edit.contains("opacity")) brush.opacity = Number(edit.at("opacity"), 0, 1);
        if (edit.contains("erase")) brush.erase = edit.at("erase").get<bool>();
        if (edit.contains("color")) {
            const auto& color = edit.at("color");
            Require(color.is_array() && color.size() == 4, "Color must be [r,g,b,a].");
            for (int i = 0; i < 4; ++i) brush.color[i] = Number(color[i], 0, 1);
        }
        const auto& points = Field(edit, "points");
        Require(points.is_array() && !points.empty() && points.size() <= 4096, "Use 1 to 4096 brush points.");
        std::vector<std::array<float, 2>> positions;
        positions.reserve(points.size());
        float distance = 0;
        for (const auto& p : points) {
            Require(p.is_array() && p.size() == 2, "Brush points must be [x,y].");
            const std::array<float, 2> pos{Number(p[0], 0, static_cast<float>(stack.Width())),
                Number(p[1], 0, static_cast<float>(stack.Height()))};
            if (!positions.empty()) distance += std::hypot(pos[0] - positions.back()[0], pos[1] - positions.back()[1]);
            positions.push_back(pos);
        }
        Require(distance * brush.size <= 20'000'000.0f, "Stroke is too large. Split it into shorter strokes.");
        core::BrushEngine engine;
        if (!engine.Begin(doc, brush, positions[0][0] - layer->props.x, positions[0][1] - layer->props.y)) return false;
        for (size_t i = 1; i < positions.size(); ++i)
            engine.Continue(positions[i][0] - layer->props.x, positions[i][1] - layer->props.y);
        engine.End();
        return true;
    }
    Fields(edit, {"op", "layer_id"});
    stack.Select(layer->id);
    if (operation == "layer.merge_down") return m_Graphics.Get().Merge(doc, false);
    if (operation == "layer.duplicate") return Duplicate(doc);
    if (operation == "layer.delete") return DeleteLayer(doc);
    if (operation == "mask.add") return AddMask(doc);
    if (operation == "mask.invert") return InvertMask(doc);
    if (operation == "mask.remove") return RemoveMask(doc);
    throw std::runtime_error("Unknown edit: " + operation);
}

Result EditorHost::Preview(const Json& args) {
    Fields(args, {"max_side"});
    auto& doc = Document();
    const int limit = args.contains("max_side") ? Int(args.at("max_side"), 64, 768) : 512;
    const auto pixels = m_Graphics.Get().ReadPixels(doc.layers);
    Require(!pixels.empty(), "Composite could not be rendered.");
    const int width = doc.layers.Width(), height = doc.layers.Height();
    const double scale = std::min(1.0, double(limit) / std::max(width, height));
    core::Image preview(std::max(1, int(width * scale)), std::max(1, int(height * scale)));
    for (int y = 0; y < preview.GetHeight(); ++y) {
        for (int x = 0; x < preview.GetWidth(); ++x) {
            const auto source = (std::size_t(y * height / preview.GetHeight()) * width + x * width / preview.GetWidth()) * 4;
            const auto dest = (std::size_t(y) * preview.GetWidth() + x) * 4;
            std::copy_n(pixels.data() + source, 4, preview.GetPixels() + dest);
        }
    }
    auto png = preview.EncodePng();
    Require(!png.empty(), "Preview could not be encoded.");
    return {{{"document_id", m_Id}, {"revision", m_Revision}, {"width", preview.GetWidth()},
        {"height", preview.GetHeight()}, {"mime_type", "image/png"}}, std::move(png)};
}

Result EditorHost::Call(const std::string& tool, const Json& args) {
    Require(args.is_object(), "Tool arguments must be an object.");
    if (tool == "inspect_document") {
        Fields(args, {});
        return {Describe(), {}};
    }
    if (tool == "preview_document") return Preview(args);
    if (tool == "sample_pixel") {
        Fields(args, {"x", "y"});
        const auto& stack = Document().layers;
        const int x = Int(Field(args, "x"), 0, stack.Width() - 1);
        const int y = Int(Field(args, "y"), 0, stack.Height() - 1);
        const auto color = m_Graphics.Get().Sample(stack, x, y);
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
            Fields(args, {"name", "width", "height", "background"});
            doc = core::Document::Create(String(Field(args, "name"), 1024),
                Int(Field(args, "width"), 1, Document::MaxDimension),
                Int(Field(args, "height"), 1, Document::MaxDimension), Background(args));
            Require(bool(doc), "Invalid document dimensions.");
        }
        Replace(std::move(doc));
        return {Describe(), {}};
    }
    auto& doc = RequireRevision(args);
    if (tool == "close_document") {
        Fields(args, {"document_id", "expected_revision", "discard"});
        Require(!doc.Dirty() || args.value("discard", false), "Unsaved changes. Save or set discard=true.");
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
                    throw std::runtime_error("Operation " + std::to_string(index + 1) + ": " + error.what());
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
        Require(changed, "No history state in that direction.");
        ++m_Revision;
        return {Describe(), {}};
    }
    if (tool == "save_document" || tool == "export_image") {
        Fields(args, {"document_id", "expected_revision", "path", "overwrite"});
        const auto path = Resolve(args, false);
        const bool overwrite = args.value("overwrite", false);
        CheckWritable(path, overwrite);
        if (tool == "save_document") {
            std::string error;
            const bool saved = doc.Save(path, error, overwrite);
            Require(saved, error);
        } else {
            Require(m_Graphics.Get().Export(doc.layers, path, overwrite), "Export failed. Use PNG, JPEG, BMP or TGA.");
        }
        return {{{"path", core::PathText(path.lexically_relative(m_Workspace))}, {"document_id", m_Id},
            {"revision", m_Revision}, {"dirty", doc.Dirty()}}, {}};
    }
    throw std::runtime_error("Unknown tool: " + tool);
}

Json EditorHost::Tools() {
    const Json text{{"type", "string"}};
    const Json boolean{{"type", "boolean"}};
    const Json positive{{"type", "integer"}, {"minimum", 1}};
    const Json integer{{"type", "integer"}};
    const Json unit{{"type", "number"}, {"minimum", 0}, {"maximum", 1}};
    const Json signedUnit{{"type", "number"}, {"minimum", -1}, {"maximum", 1}};
    const Json layer{{"layer_id", positive}};
    const Json target{{"type", "string"}, {"enum", {"pixels", "mask"}}};
    const Json layerTarget{{"layer_id", positive}, {"target", target}};
    const Json revision{{"document_id", positive}, {"expected_revision", positive}};
    const Json revisionKeys{"document_id", "expected_revision"};
    Json output = revision;
    output["path"] = text;
    output["overwrite"] = boolean;
    Json close = revision;
    close["discard"] = boolean;
    const Json array = {{"type", "array"}, {"minItems", 4}, {"maxItems", 4}};
    Json background = array;
    background["items"] = {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}};
    Json color = array;
    color["items"] = unit;
    Json edits = Json::array({
        Operation("layer.add", {{"kind", {{"type", "string"}, {"enum", {"raster", "brightness_contrast", "levels"}}}},
            {"name", text}}, {"kind"}),
        Operation("layer.update", {{"layer_id", positive}, {"name", text}, {"opacity", unit},
            {"visible", boolean}, {"locked", boolean}, {"blend", {{"type", "integer"}, {"minimum", 0}, {"maximum", 5}}},
            {"x", integer}, {"y", integer}, {"brightness", signedUnit}, {"contrast", signedUnit},
            {"black_point", unit}, {"white_point", unit}, {"gamma", {{"type", "number"}, {"minimum", 0.1}, {"maximum", 10}}}}, Json::array()),
        Operation("layer.select", layerTarget, Json::array()),
        Operation("layer.reorder", {{"layer_id", positive}, {"index", {{"type", "integer"}, {"minimum", 0}}}}, {"index"}),
        Operation("layer.duplicate", layer, Json::array()),
        Operation("layer.delete", layer, Json::array()),
        Operation("layer.merge_down", layer, Json::array()),
        Operation("layer.merge_visible", Json::object(), Json::array()),
        Operation("selection.rectangle", {{"x", integer}, {"y", integer}, {"width", positive}, {"height", positive}},
            {"x", "y", "width", "height"}),
        Operation("selection.clear", Json::object(), Json::array()),
        Operation("selection.all", Json::object(), Json::array()),
        Operation("selection.clear_pixels", layerTarget, Json::array()),
        Operation("mask.add", layer, Json::array()),
        Operation("mask.invert", layer, Json::array()),
        Operation("mask.remove", layer, Json::array()),
        Operation("brush.stroke", {{"layer_id", positive}, {"target", target}, {"size", {{"type", "number"}, {"minimum", 1}, {"maximum", 500}}},
            {"hardness", unit}, {"opacity", unit}, {"color", color}, {"erase", boolean},
            {"points", {{"type", "array"}, {"minItems", 1}, {"maxItems", 4096}, {"items",
                {{"type", "array"}, {"minItems", 2}, {"maxItems", 2}, {"items", {{"type", "number"}, {"minimum", 0}}}}}}}}, {"points"})
    });
    Json batch = revision;
    batch["label"] = {{"type", "string"}, {"minLength", 1}, {"maxLength", 160}};
    batch["operations"] = {{"type", "array"}, {"minItems", 1}, {"maxItems", 64}, {"items", {{"oneOf", edits}}}};
    auto previewEdit = batch;
    previewEdit["max_side"] = {{"type", "integer"}, {"minimum", 64}, {"maximum", 768}};
    return Json::array({
        Tool("open_document", "Open a layered GSP or raster image from a workspace-relative path.", {{"path", text}}, {"path"}),
        Tool("new_document", "Create a raster document with an optional RGBA background in [0,255].",
            {{"name", text}, {"width", positive}, {"height", positive}, {"background", background}}, {"name", "width", "height"}),
        Tool("inspect_document", "Read the document revision, layers in bottom-to-top order, selection and history.", Json::object()),
        Tool("edit_document", "Apply ordered operations as one reversible history entry. Omit layer_id to act on the currently selected layer. A new layer becomes selected. Brush points are top-left-origin document pixels; tone values are -1 to 1.", batch,
            {"document_id", "expected_revision", "operations"}),
        Tool("preview_edit", "Return a PNG of proposed edits and roll back the proposal. Use edit_document with the same revision to apply it.", previewEdit,
            {"document_id", "expected_revision", "operations"}),
        Tool("undo_document", "Undo a committed edit group.", revision, revisionKeys),
        Tool("redo_document", "Redo a committed edit group.", revision, revisionKeys),
        Tool("preview_document", "Return a PNG preview of the current composite.", {{"max_side", {{"type", "integer"}, {"minimum", 64}, {"maximum", 768}}}}),
        Tool("sample_pixel", "Read a composite pixel as RGBA bytes at top-left-origin document coordinates.",
            {{"x", integer}, {"y", integer}}, {"x", "y"}),
        Tool("save_document", "Save as a layered .gsp project. Existing output requires overwrite=true.", output,
            {"document_id", "expected_revision", "path"}),
        Tool("export_image", "Export the composite as PNG, JPEG, BMP or TGA. Existing output requires overwrite=true.", output,
            {"document_id", "expected_revision", "path"}),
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
