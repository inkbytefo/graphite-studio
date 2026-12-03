#include "core/Document.h"
#include "core/Image.h"
#include "core/DocumentCommands.h"
#include "core/StagedFile.h"
#include "core/VectorSvg.h"
#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace core {
namespace {
constexpr std::array<char, 8> Magic{'G', 'R', 'A', 'P', 'H', 'I', 'T', 'E'};
constexpr std::uint32_t HierarchyVersion = 5;
constexpr std::uint32_t CropVersion = 6;
constexpr std::uint32_t AffineVersion = 7;
constexpr std::uint32_t ColorVersion = 8;
constexpr std::uint32_t VectorVersion = 9;
constexpr auto Version = VectorVersion;
constexpr auto NameLimit = Document::MaxNameBytes;

void Write(std::ostream& out, std::uint32_t value) {
    const unsigned char bytes[] = {static_cast<unsigned char>(value), static_cast<unsigned char>(value >> 8),
        static_cast<unsigned char>(value >> 16), static_cast<unsigned char>(value >> 24)};
    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
}

std::uint32_t Read(std::istream& in) {
    unsigned char bytes[4];
    in.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8) |
        (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
}

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void WriteName(std::ostream& out, const std::string& text) {
    Require(text.size() <= NameLimit, "Project name or layer name is too long.");
    Write(out, static_cast<std::uint32_t>(text.size()));
    out.write(text.data(), text.size());
}

std::string ReadName(std::istream& in) {
    const auto length = Read(in);
    Require(length && length <= NameLimit, "Invalid project or layer name.");
    std::string text(length, '\0');
    in.read(text.data(), length);
    Require(text.find('\0') == std::string::npos, "Invalid project or layer name.");
    return text;
}

void WriteVectors(std::ostream& out, const VectorArtwork& artwork) {
    Require(ValidVectors(artwork), "Invalid saved vector paths.");
    Write(out, static_cast<std::uint32_t>(artwork.size()));
    for (const auto& shape : artwork) {
        Write(out, static_cast<std::uint32_t>(shape.rule));
        for (const auto& color : {shape.fill, shape.stroke})
            out.write(reinterpret_cast<const char*>(color.data()), color.size());
        Write(out, std::bit_cast<std::uint32_t>(shape.strokeWidth));
        Write(out, static_cast<std::uint32_t>(shape.cap));
        Write(out, static_cast<std::uint32_t>(shape.join));
        Write(out, std::bit_cast<std::uint32_t>(shape.miterLimit));
        Write(out, static_cast<std::uint32_t>(shape.contours.size()));
        for (const auto& contour : shape.contours) {
            Write(out, contour.closed ? 1u : 0u);
            Write(out, static_cast<std::uint32_t>(contour.nodes.size()));
            for (const auto& node : contour.nodes)
                for (const auto point : {node.point, node.in, node.out})
                    for (const auto v : {point.x, point.y}) Write(out, std::bit_cast<std::uint32_t>(v));
        }
    }
}

std::shared_ptr<const VectorArtwork> ReadVectors(std::istream& in) {
    const auto size = Read(in);
    Require(size <= MaxVectorShapes, "Too many vector shapes.");
    VectorArtwork artwork(size);
    std::size_t remaining = MaxVectorNodes;
    for (auto& shape : artwork) {
        shape.rule = static_cast<VectorFillRule>(Read(in));
        for (auto* color : {&shape.fill, &shape.stroke})
            in.read(reinterpret_cast<char*>(color->data()), color->size());
        shape.strokeWidth = std::bit_cast<float>(Read(in));
        shape.cap = static_cast<VectorStrokeCap>(Read(in));
        shape.join = static_cast<VectorStrokeJoin>(Read(in));
        shape.miterLimit = std::bit_cast<float>(Read(in));
        const auto count = Read(in);
        Require(count > 0 && count <= MaxVectorContours, "Invalid vector contour count.");
        shape.contours.resize(count);
        for (auto& contour : shape.contours) {
            const auto closed = Read(in), nodes = Read(in);
            Require(closed <= 1 && nodes >= 2 && nodes <= remaining, "Invalid vector node count.");
            remaining -= nodes;
            contour.closed = closed != 0;
            contour.nodes.resize(nodes);
            for (auto& node : contour.nodes)
                for (auto* point : {&node.point, &node.in, &node.out})
                    for (auto* value : {&point->x, &point->y}) *value = std::bit_cast<float>(Read(in));
        }
    }
    Require(ValidVectors(artwork), "Invalid vector geometry or style.");
    return std::make_shared<const VectorArtwork>(std::move(artwork));
}

std::string LowerExtension(const std::filesystem::path& path) {
    auto extension = PathText(path.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

bool IsProject(const std::filesystem::path& path) { return LowerExtension(path) == ".gsp"; }

} // namespace

std::unique_ptr<Document> Document::Open(const std::filesystem::path& path, std::string& error) {
    try {
        if (IsProject(path)) return OpenProject(path);
        if (LowerExtension(path) == ".svg") {
            SvgVectors svg;
            if (!ReadVectorSvg(path, svg, error)) return {};
            auto name = PathText(path.stem());
            if (name.empty() || name.size() > MaxNameBytes) name = "SVG artwork";
            auto doc = std::unique_ptr<Document>(new Document(name, svg.width, svg.height));
            LayerProperties props{name};
            props.kind = LayerKind::Vector;
            props.vectors = std::make_shared<const VectorArtwork>(std::move(svg.artwork));
            Require(doc->layers.Insert(0, std::move(props)) != nullptr, "SVG exceeds the document budget.");
            doc->history.Commit(doc->layers, "Open SVG");
            doc->m_SavedRevision = doc->history.CurrentRevision();
            return doc;
        }
        Image image;
        Require(image.LoadFromFile(PathText(path)), "Could not decode this image or its dimensions exceed the canvas limit.");
        auto name = PathText(path.stem());
        if (name.empty()) name = "Untitled";
        auto doc = std::unique_ptr<Document>(new Document(std::move(name), image.GetWidth(), image.GetHeight()));
        doc->layers.Insert(0, {"Background"}, image.TakePixels());
        doc->history.Commit(doc->layers, "Open image");
        doc->m_SavedRevision = doc->history.CurrentRevision();
        return doc;
    } catch (const std::ios_base::failure&) {
        error = "Could not read the project. Check the path and file completeness.";
    } catch (const std::exception& exception) {
        error = exception.what();
    }
    return {};
}

std::unique_ptr<Document> Document::OpenProject(const std::filesystem::path& path) {
    std::ifstream in;
    in.exceptions(std::ios::badbit | std::ios::failbit);
    in.open(path, std::ios::binary);
    std::array<char, Magic.size()> signature{};
    in.read(signature.data(), signature.size());
    Require(signature == Magic, "This is not a Graphite Studio project.");
    const auto version = Read(in);
    Require(version >= 1 && version <= Version, "This Graphite Studio project uses an unsupported version.");
    const auto width = Read(in), height = Read(in);
    Require(width <= MaxDimension && height <= MaxDimension && ValidDimensions(width, height),
        "Invalid project dimensions.");
    const auto count = Read(in), selected = Read(in);
    Require(count > 0 && count <= LayerStack::LayerLimit && selected < count, "Invalid project layer stack.");
    auto doc = std::unique_ptr<Document>(new Document(ReadName(in), width, height));
    if (version >= 4) {
        const auto ppi = Read(in);
        Require(ppi <= LayerStack::MaxPpi && doc->layers.SetResolutionPpi(static_cast<int>(ppi)),
            "Invalid print resolution.");
    }
    if (version >= CropVersion) {
        const auto x = Read(in), y = Read(in), w = Read(in), h = Read(in);
        Require(x <= width && y <= height && w <= width && h <= height &&
            doc->layers.SetCanvasBounds({static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)}),
            "Invalid canvas bounds.");
    }
    std::vector<std::uint32_t> selection;
    if (version >= 5) {
        const auto size = Read(in);
        Require(size > 0 && size <= count, "Invalid layer selection.");
        std::vector<bool> seen(count);
        for (std::uint32_t i = 0; i < size; ++i) {
            const auto index = Read(in);
            Require(index < count && !seen[index], "Invalid selected layer reference.");
            seen[index] = true;
            selection.push_back(index);
        }
        Require(selection.back() == selected, "Invalid active layer reference.");
    }
    const auto pixels = std::size_t(width) * height;
    auto readRaster = [&](std::size_t size) {
        Bytes bytes(size);
        in.read(reinterpret_cast<char*>(bytes.data()), size);
        return bytes;
    };
    std::vector<std::uint32_t> parents;
    parents.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        LayerProperties props{ReadName(in)};
        const auto kind = Read(in), flags = Read(in), blend = Read(in);
        Require(kind <= (version == 1 ? 1u : version == 2 ? 2u : version < 5 ? 4u : version < ColorVersion ? 5u : version < VectorVersion ? 6u : 7u) && flags <= (version >= 5 ? 15u : 7u) && blend < std::uint32_t(BlendMode::Count), "Invalid layer metadata.");
        props.kind = static_cast<LayerKind>(kind);
        props.visible = flags & 1;
        props.locked = flags & 2;
        props.blend = static_cast<BlendMode>(blend);
        props.opacity = std::bit_cast<float>(Read(in));
        props.x = std::bit_cast<std::int32_t>(Read(in));
        props.y = std::bit_cast<std::int32_t>(Read(in));
        if (version >= AffineVersion && props.kind == LayerKind::Raster) {
            auto& t = props.affine;
            for (auto* value : {&t.scaleX, &t.scaleY, &t.degrees, &t.pivotX, &t.pivotY})
                *value = std::bit_cast<float>(Read(in));
            Require(ValidAffine(t), "Invalid layer transform.");
        }
        props.brightness = std::bit_cast<float>(Read(in));
        props.contrast = std::bit_cast<float>(Read(in));
        if (version >= 2) {
            props.blackPoint = std::bit_cast<float>(Read(in));
            props.whitePoint = std::bit_cast<float>(Read(in));
            props.gamma = std::bit_cast<float>(Read(in));
        }
        if (version >= 3 && props.kind == LayerKind::Curves) {
            const auto readCurve = [&](ToneCurve& curve) {
                const auto size = Read(in);
                Require(size >= 2 && size <= MaxCurvePoints, "Invalid curve point count.");
                curve.resize(size);
                for (auto& [x, y] : curve) {
                    x = std::bit_cast<float>(Read(in));
                    y = std::bit_cast<float>(Read(in));
                }
            };
            readCurve(props.curve);
            if (version >= ColorVersion)
                for (auto& curve : props.channelCurves) readCurve(curve);
        }
        if (version >= 3 && props.kind == LayerKind::BlackWhite)
            for (auto& weight : props.mix) weight = std::bit_cast<float>(Read(in));
        if (version >= ColorVersion && props.kind == LayerKind::HueSaturation) {
            props.hue = std::bit_cast<float>(Read(in));
            props.saturation = std::bit_cast<float>(Read(in));
        }
        Require(props.opacity >= 0 && props.opacity <= 1 && props.x >= -MaxDimension && props.x <= MaxDimension &&
            props.y >= -MaxDimension && props.y <= MaxDimension &&
            commands::ValidTone(props),
            "Invalid layer properties.");
        if (version >= 5) {
            const auto parent = Read(in);
            Require(parent <= count, "Invalid group reference.");
            parents.push_back(parent);
            props.clipped = flags & 8;
            Require((props.kind != LayerKind::Group && props.kind != LayerKind::Vector) || (!props.x && !props.y),
                "Invalid non-raster layer placement.");
        }
        if (props.kind == LayerKind::Vector) props.vectors = ReadVectors(in);
        const bool masked = flags & 4;
        Require(doc->layers.HasCapacity(props.kind, masked), "Project exceeds the layer storage limit.");
        Bytes image = props.kind == LayerKind::Raster ? readRaster(pixels * 4) : Bytes{};
        Bytes mask = masked ? readRaster(pixels) : Bytes{};
        Require(doc->layers.Insert(i, std::move(props), std::move(image), std::move(mask)) != nullptr,
                "Project exceeds the layer storage limit.");
    }
    for (std::uint32_t i = 0; i < parents.size(); ++i)
        if (parents[i])
            Require(doc->layers.SetParent(doc->layers.At(i)->id, doc->layers.At(parents[i] - 1)->id),
                "Invalid group cycle, parent or nesting depth.");
    Require(in.peek() == std::char_traits<char>::eof(), "Unexpected data at the end of the project.");
    if (selection.empty()) doc->layers.Select(doc->layers.At(selected)->id);
    else {
        std::vector<std::uint64_t> ids;
        for (const auto index : selection) ids.push_back(doc->layers.At(index)->id);
        doc->layers.SelectMany(ids);
    }
    doc->history.Commit(doc->layers, "Open project");
    doc->m_Path = path;
    doc->m_SavedRevision = doc->history.CurrentRevision();
    return doc;
}

bool Document::WriteSnapshot(const ProjectSaveSnapshot& snapshot, const std::filesystem::path& path,
                             std::string& error, bool replace, const TransferCallback& callback) {
    try {
        CheckTransfer(callback, 0);
        Require(IsProject(path), "Use a .gsp extension for projects.");
        Require(ValidDimensions(snapshot.width, snapshot.height), "Invalid saved canvas dimensions.");
        const auto& layers = snapshot.layers;
        const auto count = layers.layers.size();
        std::size_t totalBytes = 0;
        for (const auto& layer : layers.layers)
            totalBytes += std::size_t(snapshot.width) * snapshot.height * (4 * !!layer.image + !!layer.mask);
        std::size_t written = 0;
        Bytes rowBand;
        const auto indexOf = [&](std::uint64_t id) {
            const auto it = std::ranges::find(layers.layers, id, &LayerSnapshot::id);
            Require(it != layers.layers.end(), "Invalid saved layer reference.");
            return static_cast<std::uint32_t>(it - layers.layers.begin());
        };
        StagedFile staging(path);
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(staging.Temporary(), std::ios::binary);
        out.write(Magic.data(), Magic.size());
        std::uint32_t version = 1;
        for (const auto& layer : layers.layers) {
            const auto kind = layer.props.kind;
            if (kind == LayerKind::Curves || kind == LayerKind::BlackWhite) version = std::max(version, 3u);
            if (kind == LayerKind::Levels) version = std::max(version, 2u);
        }
        if (layers.resolutionPpi != LayerStack::DefaultPpi) version = std::max(version, 4u);
        if (layers.multiSelection.size() > 1 || std::ranges::any_of(layers.layers, [](const auto& layer) {
            return layer.props.kind == LayerKind::Group || layer.props.clipped;
        })) version = HierarchyVersion;
        const auto crop = layers.crop.Empty() ? Rect{0, 0, snapshot.width, snapshot.height} : layers.crop;
        if (!layers.crop.Empty()) version = CropVersion;
        for (const auto& layer : layers.layers)
            if (layer.props.affine != AffineTransform{}) version = AffineVersion;
        for (const auto& layer : layers.layers) {
            const auto& props = layer.props;
            if (props.kind == LayerKind::HueSaturation ||
                (props.kind == LayerKind::Curves &&
                 std::any_of(props.channelCurves.begin(), props.channelCurves.end(),
                     [](const auto& curve) { return curve != IdentityToneCurve; }))) version = ColorVersion;
        }
        if (std::ranges::any_of(layers.layers, [](const auto& layer) {
            return layer.props.kind == LayerKind::Vector;
        })) version = VectorVersion;
        Write(out, version);
        Write(out, snapshot.width);
        Write(out, snapshot.height);
        Write(out, count);
        Write(out, indexOf(layers.selected));
        WriteName(out, snapshot.name);
        if (version >= 4) Write(out, layers.resolutionPpi);
        if (version >= CropVersion)
            for (const int value : {crop.x, crop.y, crop.w, crop.h}) Write(out, value);
        if (version >= 5) {
            Write(out, layers.multiSelection.size());
            for (const auto id : layers.multiSelection) Write(out, indexOf(id));
        }
        for (const auto& layer : layers.layers) {
            const auto& props = layer.props;
            WriteName(out, props.name);
            Write(out, static_cast<std::uint32_t>(props.kind));
            Write(out, (props.visible ? 1 : 0) | (props.locked ? 2 : 0) | (layer.mask ? 4 : 0) | (props.clipped ? 8 : 0));
            Write(out, static_cast<std::uint32_t>(props.blend));
            Write(out, std::bit_cast<std::uint32_t>(props.opacity));
            Write(out, std::bit_cast<std::uint32_t>(std::int32_t(props.x)));
            Write(out, std::bit_cast<std::uint32_t>(std::int32_t(props.y)));
            if (version >= AffineVersion && props.kind == LayerKind::Raster) {
                const auto& t = props.affine;
                for (const float value : {t.scaleX, t.scaleY, t.degrees, t.pivotX, t.pivotY})
                    Write(out, std::bit_cast<std::uint32_t>(value));
            }
            Write(out, std::bit_cast<std::uint32_t>(props.brightness));
            Write(out, std::bit_cast<std::uint32_t>(props.contrast));
            if (version >= 2) {
                Write(out, std::bit_cast<std::uint32_t>(props.blackPoint));
                Write(out, std::bit_cast<std::uint32_t>(props.whitePoint));
                Write(out, std::bit_cast<std::uint32_t>(props.gamma));
            }
            if (props.kind == LayerKind::Curves) {
                const auto writeCurve = [&](const ToneCurve& curve) {
                    Write(out, static_cast<std::uint32_t>(curve.size()));
                    for (const auto& [x, y] : curve) {
                        Write(out, std::bit_cast<std::uint32_t>(x));
                        Write(out, std::bit_cast<std::uint32_t>(y));
                    }
                };
                writeCurve(props.curve);
                if (version >= ColorVersion)
                    for (const auto& curve : props.channelCurves) writeCurve(curve);
            }
            if (props.kind == LayerKind::BlackWhite)
                for (const auto weight : props.mix) Write(out, std::bit_cast<std::uint32_t>(weight));
            if (props.kind == LayerKind::HueSaturation) {
                Write(out, std::bit_cast<std::uint32_t>(props.hue));
                Write(out, std::bit_cast<std::uint32_t>(props.saturation));
            }
            if (version >= 5) Write(out, props.parent ? indexOf(props.parent) + 1 : 0);
            if (props.kind == LayerKind::Vector) {
                CheckTransfer(callback, 1 + static_cast<int>(96ULL * written / std::max<std::size_t>(1, totalBytes)));
                Require(bool(props.vectors), "Missing saved vector geometry.");
                WriteVectors(out, *props.vectors);
            }
            for (const auto& [raster, channels] : {std::pair{layer.image, 4}, std::pair{layer.mask, 1}}) {
                if (!raster) continue;
                constexpr int side = Raster::TileSize;
                const int columns = (snapshot.width + side - 1) / side;
                const int rows = (snapshot.height + side - 1) / side;
                const int rowBytes = snapshot.width * channels;
                Require(raster->size() == std::size_t(columns) * rows, "Invalid saved raster.");
                for (int band = 0; band < rows; ++band) {
                    CheckTransfer(callback, 1 + static_cast<int>(96ULL * written / totalBytes));
                    const int lines = std::min(side, snapshot.height - band * side);
                    rowBand.resize(std::size_t(rowBytes) * lines);
                    for (int column = 0; column < columns; ++column) {
                        const int x = column * side;
                        const int tileRowBytes = std::min(side, snapshot.width - x) * channels;
                        const auto& tile = (*raster)[std::size_t(band) * columns + column];
                        Require(tile && tile->size() == std::size_t(tileRowBytes) * lines, "Invalid saved raster tile.");
                        for (int line = 0; line < lines; ++line)
                            std::copy_n(tile->data() + line * tileRowBytes, tileRowBytes,
                                rowBand.data() + line * rowBytes + x * channels);
                    }
                    out.write(reinterpret_cast<const char*>(rowBand.data()), static_cast<std::streamsize>(rowBand.size()));
                    written += rowBand.size();
                }
            }
        }
        out.close();
        CheckTransfer(callback, 98, true);
        staging.Publish(replace);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Document::SaveCopy(const std::filesystem::path& path, std::string& error, bool replace) const {
    try {
        return WriteSnapshot(CaptureSaveSnapshot(), path, error, replace);
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Document::Save(const std::filesystem::path& path, std::string& error, bool replace) {
    auto savedPath = path;
    const auto revision = history.CurrentRevision();
    if (!SaveCopy(savedPath, error, replace)) return false;
    RecordSnapshotSave(std::move(savedPath), revision);
    return true;
}

std::unique_ptr<Document> Document::Recover(const std::filesystem::path& path, std::string& error) {
    if (!IsProject(path)) {
        error = "Choose a Graphite project snapshot.";
        return {};
    }
    auto document = Open(path, error);
    if (document) {
        document->m_Path.clear();
        document->m_SavedRevision = 0;
    }
    return document;
}

} // namespace core
