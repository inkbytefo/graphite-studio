#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace core {

// Document-space pixel edges (y down). Control points are absolute.
struct VectorPoint {
    float x = 0, y = 0;
    bool operator==(const VectorPoint&) const = default;
};
struct VectorNode {
    VectorPoint point, in, out;
    bool operator==(const VectorNode&) const = default;
};
struct VectorContour {
    std::vector<VectorNode> nodes;
    bool closed = false;
    bool operator==(const VectorContour&) const = default;
};
enum class VectorFillRule : std::uint32_t { NonZero, EvenOdd };
enum class VectorStrokeCap : std::uint32_t { Round, Butt, Square };
enum class VectorStrokeJoin : std::uint32_t { Round, Bevel, Miter };
struct VectorShape {
    std::vector<VectorContour> contours;
    std::array<std::uint8_t, 4> fill{42, 84, 132, 255}, stroke{};
    float strokeWidth = 1.0f;
    VectorFillRule rule = VectorFillRule::EvenOdd;
    VectorStrokeCap cap = VectorStrokeCap::Round;
    VectorStrokeJoin join = VectorStrokeJoin::Round;
    float miterLimit = 4.0f;
    bool operator==(const VectorShape&) const = default;
};
using VectorArtwork = std::vector<VectorShape>;
inline constexpr std::size_t MaxVectorShapes = 128, MaxVectorContours = 64, MaxVectorNodes = 4096;
inline constexpr float MaxVectorCoordinate = 32768.0f, MaxVectorStroke = 1024.0f;
inline VectorNode VectorCorner(VectorPoint p) { return {p, p, p}; }
[[nodiscard]] bool ValidVectors(const VectorArtwork& artwork);
std::size_t VectorBytes(const VectorArtwork& artwork);
VectorShape VectorRectangle(VectorPoint a, VectorPoint b);
VectorShape VectorEllipse(VectorPoint a, VectorPoint b);
void MoveVectorShape(VectorShape& shape, VectorPoint offset);

class Document;
namespace commands {
bool SetVectors(Document& doc, std::uint64_t layer, VectorArtwork artwork, const char* label = "Edit vector paths");
}
}
