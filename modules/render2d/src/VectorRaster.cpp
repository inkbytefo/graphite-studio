#include "render2d/VectorRaster.h"
#include <blend2d/blend2d.h>
#include <algorithm>
#include <cstring>

namespace render2d {
namespace {
BLRgba32 Color(const std::array<std::uint8_t, 4>& c) {
    return BLRgba32(c[0], c[1], c[2], c[3]);
}
bool Append(BLPath& path, const core::VectorContour& contour) {
    const auto first = contour.nodes.front().point;
    if (path.move_to(first.x, first.y) != BL_SUCCESS) return false;
    const auto size = contour.nodes.size();
    const auto count = size - (contour.closed ? 0 : 1);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& a = contour.nodes[i];
        const auto& b = contour.nodes[(i + 1) % size];
        const auto result = a.point == a.out && b.point == b.in ? path.line_to(b.point.x, b.point.y)
            : path.cubic_to(a.out.x, a.out.y, b.in.x, b.in.y, b.point.x, b.point.y);
        if (result != BL_SUCCESS) return false;
    }
    return !contour.closed || path.close() == BL_SUCCESS;
}
}

bool RasterizeVectors(const core::VectorArtwork& artwork, core::Rect tile, core::Bytes& pixels) {
    if (tile.Empty() || tile.w > 8192 || tile.h > 8192 || std::size_t(tile.w) * tile.h > 32u * 1024 * 1024 ||
        !core::ValidVectors(artwork)) return false;
    BLImage image;
    if (image.create(tile.w, tile.h, BL_FORMAT_PRGB32) != BL_SUCCESS) return false;
    BLContext context;
    if (context.begin(image) != BL_SUCCESS || context.clear_all() != BL_SUCCESS ||
        context.translate(-double(tile.x), -double(tile.y)) != BL_SUCCESS) return false;
    for (const auto& shape : artwork) {
        BLPath path;
        for (const auto& contour : shape.contours) if (!Append(path, contour)) return false;
        if (shape.fill[3] && (context.set_fill_rule(shape.rule == core::VectorFillRule::EvenOdd
            ? BL_FILL_RULE_EVEN_ODD : BL_FILL_RULE_NON_ZERO) != BL_SUCCESS ||
            context.fill_path(path, Color(shape.fill)) != BL_SUCCESS)) return false;
        if (shape.stroke[3] && shape.strokeWidth > 0 && (
            context.set_stroke_caps(shape.cap == core::VectorStrokeCap::Round ? BL_STROKE_CAP_ROUND :
                shape.cap == core::VectorStrokeCap::Square ? BL_STROKE_CAP_SQUARE : BL_STROKE_CAP_BUTT) != BL_SUCCESS ||
            context.set_stroke_join(shape.join == core::VectorStrokeJoin::Round ? BL_STROKE_JOIN_ROUND :
                shape.join == core::VectorStrokeJoin::Bevel ? BL_STROKE_JOIN_BEVEL : BL_STROKE_JOIN_MITER_BEVEL) != BL_SUCCESS ||
            context.set_stroke_miter_limit(shape.miterLimit) != BL_SUCCESS ||
            context.set_stroke_width(shape.strokeWidth) != BL_SUCCESS ||
            context.stroke_path(path, Color(shape.stroke)) != BL_SUCCESS)) return false;
    }
    if (context.end() != BL_SUCCESS) return false;
    BLImageData data;
    if (image.get_data(&data) != BL_SUCCESS) return false;
    pixels.resize(std::size_t(tile.w) * tile.h * 4);
    for (int y = 0; y < tile.h; ++y) {
        const auto* row = static_cast<const unsigned char*>(data.pixel_data) + y * data.stride;
        for (int x = 0; x < tile.w; ++x) {
            std::uint32_t prgb;
            std::memcpy(&prgb, row + x * 4, sizeof(prgb));
            auto* out = pixels.data() + (std::size_t(y) * tile.w + x) * 4;
            const unsigned alpha = prgb >> 24;
            for (int c = 0; c < 3; ++c) {
                const auto premultiplied = (prgb >> (16 - 8 * c)) & 255u;
                out[c] = static_cast<std::uint8_t>(alpha ? std::min((premultiplied * 255u + alpha / 2) / alpha, 255u) : 0u);
            }
            out[3] = static_cast<std::uint8_t>(alpha);
        }
    }
    return true;
}
}
