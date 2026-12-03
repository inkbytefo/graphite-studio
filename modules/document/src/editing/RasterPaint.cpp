#include "core/RasterPaint.h"

#include "core/BlendMath.h"
#include "core/DocumentCommands.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace core::commands {
namespace {

bool UnitColor(const std::array<float, 4>& color) {
    return std::all_of(color.begin(), color.end(), [](float channel) {
        return channel >= 0.0f && channel <= 1.0f;
    });
}

bool Deposit(unsigned char* pixel, int channels, const std::array<float, 4>& color, float alpha) {
    if (alpha <= 0.0f) return false;
    if (channels == 1) {
        const float gray = color[0] * .2126f + color[1] * .7152f + color[2] * .0722f;
        const auto next = FloatToByte(std::lerp(ByteToFloat(*pixel), gray, alpha));
        if (*pixel == next) return false;
        *pixel = next;
        return true;
    }

    float r = ByteToFloat(pixel[0]), g = ByteToFloat(pixel[1]);
    float b = ByteToFloat(pixel[2]), a = ByteToFloat(pixel[3]);
    AlphaCompositeOver(color[0], color[1], color[2], alpha, r, g, b, a);
    const unsigned char next[]{FloatToByte(r), FloatToByte(g), FloatToByte(b), FloatToByte(a)};
    if (std::equal(std::begin(next), std::end(next), pixel)) return false;
    std::copy_n(next, 4, pixel);
    return true;
}

} // namespace

bool PaintRaster(Document& document, const char* label,
                 const std::function<std::array<float, 4>(float, float)>& shade) {
    if (!label || !shade || !CanPaint(document)) return false;

    auto& stack = document.layers;
    auto& layer = *stack.Selected();
    auto& raster = stack.EditingMask() ? *layer.mask : *layer.image;
    const auto& props = layer.props;
    const auto visible = document.selection.Empty() ? stack.CanvasBounds()
        : Intersect(stack.CanvasBounds(), document.selection);
    const auto toCanvas = LayerToCanvas(props.x, props.y, props.affine);
    const auto toRaster = CanvasToLayer(props.x, props.y, props.affine);
    const int width = raster.Width(), channels = raster.Channels();
    const auto candidate = Intersect({0, 0, width, raster.Height()}, toRaster.Bounds(visible));
    if (candidate.Empty()) return true;

    const auto before = raster.Capture();
    int left = candidate.x + candidate.w, top = candidate.y + candidate.h;
    int right = candidate.x, bottom = candidate.y;
    const auto actualBounds = [&] {
        return Rect{left, top, right - left, bottom - top};
    };
    try {
        for (int y = candidate.y; y < candidate.y + candidate.h; ++y) {
            for (int x = candidate.x; x < candidate.x + candidate.w; ++x) {
                const auto [cx, cy] = toCanvas.Map(x + .5f, y + .5f);
                if (cx < visible.x || cy < visible.y ||
                    cx >= visible.x + visible.w || cy >= visible.y + visible.h) continue;
                const auto coverage = document.SelectionCoverage(static_cast<int>(cx), static_cast<int>(cy));
                if (!coverage) continue;
                const auto color = shade(cx, cy);
                if (!UnitColor(color)) throw std::invalid_argument("Paint color must be finite RGBA in [0,1].");
                auto* const pixel = raster.Pixels().data() + (std::size_t(y) * width + x) * channels;
                if (!Deposit(pixel, channels, color, color[3] * ByteToFloat(coverage))) continue;
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }
        }
    } catch (...) {
        const auto changed = actualBounds();
        if (!changed.Empty()) {
            raster.Changed(changed);
            raster.Restore(before);
        }
        throw;
    }

    const auto changed = actualBounds();
    if (!changed.Empty()) {
        raster.Changed(changed);
        Commit(document, label);
    }
    return true;
}

bool FillSelection(Document& document, const std::array<float, 4>& color) {
    if (document.selection.Empty() || !UnitColor(color)) return false;
    return PaintRaster(document, "Fill selection", [&color](float, float) { return color; });
}

} // namespace core::commands
