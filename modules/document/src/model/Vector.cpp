#include "core/Vector.h"
#include "core/Document.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace core {
namespace {
bool ValidPoint(VectorPoint p) {
    return std::abs(p.x) <= MaxVectorCoordinate && std::abs(p.y) <= MaxVectorCoordinate;
}
}

bool ValidVectors(const VectorArtwork& artwork) {
    if (artwork.size() > MaxVectorShapes) return false;
    std::size_t nodes = 0;
    for (const auto& shape : artwork) {
        if (shape.contours.empty() || shape.contours.size() > MaxVectorContours ||
            !(shape.strokeWidth >= 0 && shape.strokeWidth <= MaxVectorStroke) ||
            !(shape.miterLimit >= 1 && shape.miterLimit <= 128) ||
            shape.cap > VectorStrokeCap::Square || shape.join > VectorStrokeJoin::Miter ||
            (shape.rule != VectorFillRule::EvenOdd && shape.rule != VectorFillRule::NonZero)) return false;
        for (const auto& contour : shape.contours) {
            if (contour.nodes.size() < 2 || contour.nodes.size() > MaxVectorNodes - nodes) return false;
            nodes += contour.nodes.size();
            for (const auto& node : contour.nodes) {
                if (!ValidPoint(node.point) || !ValidPoint(node.in) || !ValidPoint(node.out)) return false;
            }
        }
    }
    return true;
}

std::size_t VectorBytes(const VectorArtwork& artwork) {
    std::size_t bytes = sizeof(VectorArtwork) + artwork.capacity() * sizeof(VectorShape);
    for (const auto& shape : artwork) {
        bytes += shape.contours.capacity() * sizeof(VectorContour);
        for (const auto& contour : shape.contours) bytes += contour.nodes.capacity() * sizeof(VectorNode);
    }
    return bytes;
}

VectorShape VectorRectangle(VectorPoint a, VectorPoint b) {
    VectorShape shape;
    shape.contours.push_back({{VectorCorner(a), VectorCorner({b.x, a.y}), VectorCorner(b),
                                VectorCorner({a.x, b.y})}, true});
    return shape;
}

VectorShape VectorEllipse(VectorPoint a, VectorPoint b) {
    const float x = (a.x + b.x) * .5f, y = (a.y + b.y) * .5f;
    const float rx = std::abs(b.x - a.x) * .5f, ry = std::abs(b.y - a.y) * .5f;
    constexpr float k = .55228475f;
    VectorShape shape;
    shape.contours.push_back({{
        {{x + rx, y}, {x + rx, y - k * ry}, {x + rx, y + k * ry}},
        {{x, y + ry}, {x + k * rx, y + ry}, {x - k * rx, y + ry}},
        {{x - rx, y}, {x - rx, y + k * ry}, {x - rx, y - k * ry}},
        {{x, y - ry}, {x - k * rx, y - ry}, {x + k * rx, y - ry}},
    }, true});
    return shape;
}

void MoveVectorShape(VectorShape& shape, VectorPoint offset) {
    for (auto& contour : shape.contours)
        for (auto& node : contour.nodes)
            for (auto* p : {&node.point, &node.in, &node.out}) {
                p->x += offset.x;
                p->y += offset.y;
            }
}

namespace commands {
bool SetVectors(Document& doc, std::uint64_t id, VectorArtwork artwork, const char* label) {
    auto* layer = doc.layers.Find(id);
    if (!layer || layer->props.kind != LayerKind::Vector || !layer->props.vectors || !ValidVectors(artwork)) return false;
    for (const auto* ancestor = layer; ancestor; ancestor = doc.layers.Find(ancestor->props.parent))
        if (ancestor->props.locked) return false;
    if (*layer->props.vectors == artwork) return true;
    const auto old = layer->props.vectors;
    layer->props.vectors = std::make_shared<const VectorArtwork>(std::move(artwork));
    if (!doc.layers.WithinStorageBudget()) {
        layer->props.vectors = old;
        return false;
    }
    Commit(doc, label);
    return true;
}
}
}
