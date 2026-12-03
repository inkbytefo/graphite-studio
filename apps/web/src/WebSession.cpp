#include "core/BrushEngine.h"
#include "core/DocumentCommands.h"
#include "core/VectorSvg.h"
#include <emscripten/bind.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace {
using namespace core;
using emscripten::val;
constexpr int MaxEdge = 2048, MaxLayers = 32;
constexpr std::size_t MaxFile = 64u * 1024 * 1024;
constexpr const char* InputFile = "/graphite-input.gsp";
constexpr const char* OutputFile = "/graphite-output.gsp";
bool Fits(int width, int height) {
    return width > 0 && height > 0 && width <= MaxEdge && height <= MaxEdge;
}
unsigned Word(const unsigned char* data) {
    return unsigned(data[0]) | unsigned(data[1]) << 8 | unsigned(data[2]) << 16 | unsigned(data[3]) << 24;
}
template<class T, std::size_t N> val Array(const std::array<T, N>& values) {
    return val::array(values.begin(), values.end());
}
val Point(VectorPoint p) { return Array(std::array{p.x, p.y}); }
val Describe(const VectorArtwork& artwork) {
    auto shapes = val::array();
    unsigned index = 0;
    for (const auto& shape : artwork) {
        auto item = val::object(), contours = val::array();
        unsigned ci = 0;
        for (const auto& contour : shape.contours) {
            auto part = val::object(), nodes = val::array();
            unsigned ni = 0;
            for (const auto& node : contour.nodes)
                nodes.set(ni++, Array(std::array{Point(node.point), Point(node.in), Point(node.out)}));
            part.set("nodes", nodes);
            part.set("closed", contour.closed);
            contours.set(ci++, part);
        }
        item.set("contours", contours);
        item.set("fill", Array(shape.fill));
        item.set("stroke", Array(shape.stroke));
        item.set("width", shape.strokeWidth);
        item.set("rule", shape.rule == VectorFillRule::EvenOdd ? "evenodd" : "nonzero");
        item.set("cap", std::array{"round", "butt", "square"}[static_cast<unsigned>(shape.cap)]);
        item.set("join", std::array{"round", "bevel", "miter"}[static_cast<unsigned>(shape.join)]);
        item.set("miter", shape.miterLimit);
        shapes.set(index++, item);
    }
    return shapes;
}

class WebSession {
public:
    WebSession() { New(640, 480); }
    bool New(int width, int height) {
        if (!Fits(width, height)) return false;
        brush.End(true);
        doc = Document::Create("Untitled", width, height, {0, 0, 0, 0});
        return bool(doc);
    }
    std::string OpenGsp() {
        std::ifstream file(InputFile, std::ios::binary | std::ios::ate);
        const auto length = file.tellg();
        if (length < 28 || length > std::streamoff(MaxFile)) return "Invalid project size (64 MiB limit).";
        file.seekg(0);
        unsigned char header[24]{};
        if (!file.read(reinterpret_cast<char*>(header), sizeof header) || std::memcmp(header, "GRAPHITE", 8))
            return "Not a Graphite project.";
        if (!Fits(int(Word(header + 12)), int(Word(header + 16))) || Word(header + 20) > MaxLayers)
            return "Web limit: 2048 × 2048 and 32 layers.";
        file.close();
        std::string error;
        auto opened = Document::Open(InputFile, error);
        if (!opened) return error;
        for (int i = 0; i < opened->layers.Count(); ++i) {
            const auto& p = opened->layers.At(i)->props;
            if (p.clipped || (p.kind != LayerKind::Raster && p.kind != LayerKind::Vector && p.kind != LayerKind::Group))
                return "Desktop project uses adjustment or clipping layers not rendered by this web build.";
        }
        brush.End(true);
        doc = std::move(opened);
        return {};
    }
    std::string OpenSvg(const std::string& name, const std::string& source) {
        SvgVectors vectors;
        std::string error;
        if (!ParseVectorSvg(source, vectors, error)) return error;
        if (!Fits(vectors.width, vectors.height)) return "Web limit: 2048 × 2048.";
        auto next = Document::Create(name, vectors.width, vectors.height, {0, 0, 0, 0});
        if (!next || !commands::AddLayer(*next, LayerKind::Vector, "SVG") ||
            !commands::SetVectors(*next, next->layers.Selected()->id, std::move(vectors.artwork))) return "Cannot create vector layer.";
        brush.End(true);
        doc = std::move(next);
        return {};
    }
    std::string SaveGsp() const {
        std::string error;
        if (doc->SaveCopy(OutputFile, error) && std::filesystem::file_size(OutputFile) > MaxFile) {
            std::filesystem::remove(OutputFile);
            return "The project exceeds the web editor’s 64 MiB save/reopen limit.";
        }
        return error;
    }
    std::string Svg() const {
        return CanExportSelectedVectors(doc->layers)
            ? EncodeVectorSvg(*doc->layers.Selected()->props.vectors, doc->layers.CanvasBounds()) : std::string{};
    }
    val State() const {
        auto result = val::object(), layers = val::array();
        const auto bounds = doc->layers.CanvasBounds();
        result.set("bounds", Array(std::array{bounds.x, bounds.y, bounds.w, bounds.h}));
        result.set("size", Array(std::array{doc->layers.Width(), doc->layers.Height()}));
        result.set("name", doc->Name());
        result.set("selected", doc->layers.SelectedIndex());
        result.set("undo", doc->history.CanUndo());
        result.set("redo", doc->history.CanRedo());
        for (int i = 0; i < doc->layers.Count(); ++i) {
            const auto& layer = *doc->layers.At(i);
            const auto& p = layer.props;
            const auto m = LayerToCanvas(p.x, p.y, p.affine);
            auto item = val::object();
            item.set("name", p.name);
            item.set("group", p.kind == LayerKind::Group);
            item.set("raster", bool(layer.image));
            item.set("mask", bool(layer.mask));
            item.set("parent", doc->layers.Index(p.parent));
            item.set("depth", doc->layers.Depth(layer.id));
            item.set("visible", p.visible);
            item.set("locked", p.locked);
            item.set("opacity", p.opacity);
            item.set("blend", static_cast<int>(p.blend));
            item.set("matrix", Array(std::array{m.x[0], m.y[0], m.x[1], m.y[1], m.x[2], m.y[2]}));
            if (p.vectors) item.set("shapes", Describe(*p.vectors));
            layers.set(i, item);
        }
        result.set("layers", layers);
        return result;
    }
    val Pixels(int index, bool mask) const {
        auto* layer = doc->layers.At(index);
        const auto* raster = layer ? (mask ? layer->mask.get() : layer->image.get()) : nullptr;
        if (!raster) return val::null();
        const auto& bytes = raster->Pixels();
        return val(emscripten::typed_memory_view(bytes.size(), bytes.data()));
    }
    bool Select(int index) {
        if (brush.Active()) return false;
        auto* layer = doc->layers.At(index);
        if (!layer) return false;
        doc->layers.Select(layer->id);
        return true;
    }
    bool Visible(int index, bool visible) {
        if (brush.Active()) return false;
        auto* layer = doc->layers.At(index);
        if (!layer) return false;
        auto props = layer->props;
        props.visible = visible;
        return commands::UpdateLayer(*doc, layer->id, props, "Layer visibility");
    }
    bool Add(bool vector) {
        if (brush.Active() || doc->layers.Count() >= MaxLayers) return false;
        if (!vector) {
            std::size_t channels = 4;
            for (int i = 0; i < doc->layers.Count(); ++i) {
                const auto& layer = *doc->layers.At(i);
                channels += 4 * bool(layer.image) + bool(layer.mask);
            }
            if (channels * doc->layers.Width() * doc->layers.Height() > MaxFile - MaxFile / 16) return false;
        }
        return commands::AddLayer(*doc, vector ? LayerKind::Vector : LayerKind::Raster);
    }
    bool History(bool redo) {
        if (brush.Active()) return false;
        return redo ? doc->history.Redo(doc->layers) : doc->history.Undo(doc->layers);
    }
    bool Begin(float x, float y, float pressure, unsigned rgb, float size, bool erase) {
        BrushParams params;
        params.size = std::clamp(size, 1.0f, 160.0f);
        params.erase = erase;
        params.color = {float((rgb >> 16) & 255) / 255, float((rgb >> 8) & 255) / 255, float(rgb & 255) / 255, 1};
        return brush.Begin(*doc, params, x, y, pressure);
    }
    void Stroke(float x, float y, float pressure) { brush.Continue(x, y, pressure); }
    void End(bool cancel) { brush.End(cancel); }
    bool AddShape(int type, float x, float y, float u, float v, unsigned rgb) {
        if (brush.Active() || std::abs(x - u) < 1 || std::abs(y - v) < 1) return false;
        auto shape = type == 0 ? VectorRectangle({x, y}, {u, v}) : VectorEllipse({x, y}, {u, v});
        shape.fill = {static_cast<unsigned char>(rgb >> 16), static_cast<unsigned char>(rgb >> 8),
            static_cast<unsigned char>(rgb), 255};
        return commands::RunBatch(*doc, "Draw vector shape", [&] {
            auto* layer = doc->layers.Selected();
            if (!layer || layer->props.kind != LayerKind::Vector) {
                if (!Add(true)) return false;
                layer = doc->layers.Selected();
            }
            auto shapes = layer->props.vectors ? *layer->props.vectors : VectorArtwork{};
            shapes.push_back(std::move(shape));
            return commands::SetVectors(*doc, layer->id, std::move(shapes));
        });
    }
    bool MoveNode(unsigned shape, unsigned contour, unsigned node, float dx, float dy) {
        const auto* layer = doc->layers.Selected();
        if (brush.Active() || !layer || !layer->props.vectors || shape >= layer->props.vectors->size()) return false;
        auto artwork = *layer->props.vectors;
        if (contour >= artwork[shape].contours.size() || node >= artwork[shape].contours[contour].nodes.size()) return false;
        auto& anchor = artwork[shape].contours[contour].nodes[node];
        for (auto* point : {&anchor.point, &anchor.in, &anchor.out}) {
            point->x += dx;
            point->y += dy;
        }
        return commands::SetVectors(*doc, layer->id, std::move(artwork), "Move vector node");
    }

private:
    std::unique_ptr<Document> doc;
    BrushEngine brush;
};
}
EMSCRIPTEN_BINDINGS(graphite_web) {
    emscripten::class_<WebSession>("WebSession").constructor<>()
        .function("reset", &WebSession::New).function("openGsp", &WebSession::OpenGsp)
        .function("openSvg", &WebSession::OpenSvg).function("saveGsp", &WebSession::SaveGsp)
        .function("svg", &WebSession::Svg).function("state", &WebSession::State)
        .function("pixels", &WebSession::Pixels).function("select", &WebSession::Select)
        .function("visible", &WebSession::Visible).function("add", &WebSession::Add)
        .function("history", &WebSession::History).function("begin", &WebSession::Begin)
        .function("stroke", &WebSession::Stroke).function("end", &WebSession::End)
        .function("addShape", &WebSession::AddShape).function("moveNode", &WebSession::MoveNode);
}
