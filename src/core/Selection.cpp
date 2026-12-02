#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>

namespace core::commands {
namespace {

bool ApplyCoverage(Document& doc, Bytes values) {
    const int width = doc.layers.Width(), height = doc.layers.Height();
    int left = width, top = height, right = 0, bottom = 0;
    for (int y = 0; y < height; ++y) {
        const auto begin = values.begin() + std::size_t(y) * width;
        const auto end = begin + width;
        const auto first = std::find_if(begin, end, [](auto value) { return value > 0; });
        if (first == end) continue;
        const auto last = std::find_if(std::make_reverse_iterator(end), std::make_reverse_iterator(begin),
            [](auto value) { return value > 0; });
        left = std::min(left, static_cast<int>(first - begin));
        right = std::max(right, static_cast<int>(last.base() - begin));
        top = std::min(top, y);
        bottom = y + 1;
    }
    if (right <= left || bottom <= top) return false;
    auto pixels = std::make_shared<const Bytes>(std::move(values));
    doc.selection = {left, top, right - left, bottom - top};
    doc.selectionPixels = std::move(pixels);
    return true;
}

void BlurAxis(const Bytes& input, Bytes& output, int count, int length, int lineStride, int pixelStride, int radius) {
    const int window = radius * 2 + 1;
    for (int line = 0; line < count; ++line) {
        const std::size_t start = std::size_t(line) * lineStride;
        const auto index = [&](int pixel) { return start + std::size_t(pixel) * pixelStride; };
        int sum = 0;
        for (int pixel = 0; pixel <= std::min(radius, length - 1); ++pixel) sum += input[index(pixel)];
        for (int pixel = 0; pixel < length; ++pixel) {
            output[index(pixel)] = static_cast<unsigned char>((sum + window / 2) / window);
            const int outgoing = pixel - radius, incoming = pixel + radius + 1;
            if (outgoing >= 0) sum -= input[index(outgoing)];
            if (incoming < length) sum += input[index(incoming)];
        }
    }
}

} // namespace

bool SelectPolygon(Document& doc, std::span<const std::array<float, 2>> points) {
    if (points.size() < 3 || points.size() > 4096) return false;
    const int width = doc.layers.Width(), height = doc.layers.Height();
    float top = float(height), bottom = 0;
    for (const auto& point : points) {
        if (!(point[0] >= 0 && point[0] <= width && point[1] >= 0 && point[1] <= height)) return false;
        top = std::min(top, point[1]);
        bottom = std::max(bottom, point[1]);
    }
    Bytes values(std::size_t(width) * height);
    std::vector<float> intersections;
    intersections.reserve(points.size());
    for (int y = int(std::floor(top)); y < int(std::ceil(bottom)); ++y) {
        const float scan = y + 0.5f;
        intersections.clear();
        for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
            const auto& a = points[j];
            const auto& b = points[i];
            if ((a[1] > scan) == (b[1] > scan)) continue;
            intersections.push_back(std::lerp(a[0], b[0], (scan - a[1]) / (b[1] - a[1])));
        }
        std::sort(intersections.begin(), intersections.end());
        for (std::size_t i = 0; i + 1 < intersections.size(); i += 2) {
            const int left = std::clamp(int(std::ceil(intersections[i] - 0.5f)), 0, width);
            const int right = std::clamp(int(std::ceil(intersections[i + 1] - 0.5f)), left, width);
            std::fill_n(values.data() + std::size_t(y) * width + left, right - left, 255);
        }
    }
    return ApplyCoverage(doc, std::move(values));
}

bool SelectColor(Document& doc, std::span<const unsigned char> rgba, std::array<unsigned char, 3> color, int tolerance) {
    const auto count = std::size_t(doc.layers.Width()) * doc.layers.Height();
    if (rgba.size() != count * 4 || tolerance < 0 || tolerance > 255) return false;
    Bytes values(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto* pixel = rgba.data() + i * 4;
        if (!pixel[3]) continue;
        const int difference = std::max({std::abs(int(pixel[0]) - color[0]), std::abs(int(pixel[1]) - color[1]),
            std::abs(int(pixel[2]) - color[2])});
        if (difference <= tolerance) values[i] = 255;
    }
    return ApplyCoverage(doc, std::move(values));
}

bool FeatherSelection(Document& doc, int radius) {
    const auto area = doc.selection;
    if (area.Empty() || radius < 1 || radius > 128) return false;
    const int width = doc.layers.Width(), height = doc.layers.Height();
    Bytes input = doc.selectionPixels ? *doc.selectionPixels : Bytes(std::size_t(width) * height);
    if (!doc.selectionPixels)
        for (int y = area.y; y < area.y + area.h; ++y)
            std::fill_n(input.data() + std::size_t(y) * width + area.x, area.w, 255);
    Bytes horizontal(input.size());
    BlurAxis(input, horizontal, height, width, width, 1, radius);
    BlurAxis(horizontal, input, width, height, 1, width, radius);
    return ApplyCoverage(doc, std::move(input));
}

} // namespace core::commands
