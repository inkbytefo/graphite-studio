#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>
#include <deque>

namespace core::commands {
namespace {

bool ApplyCoverage(Document& doc, Bytes values, bool allowEmpty = false) {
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
    if (right <= left || bottom <= top) return allowEmpty && SetSelection(doc, {});
    auto pixels = std::make_shared<const Bytes>(std::move(values));
    doc.selection = {left, top, right - left, bottom - top};
    doc.selectionPixels = std::move(pixels);
    return true;
}

Rect ClipToVisible(const Document& doc, Rect bounds) {
    if (bounds.Empty()) return {};
    const auto canvas = doc.layers.CanvasBounds();
    const auto x = std::max(bounds.x, canvas.x), y = std::max(bounds.y, canvas.y);
    const auto right = std::min(std::int64_t(bounds.x) + bounds.w, std::int64_t(canvas.x) + canvas.w);
    const auto bottom = std::min(std::int64_t(bounds.y) + bounds.h, std::int64_t(canvas.y) + canvas.h);
    return right > x && bottom > y ? Rect{x, y, int(right - x), int(bottom - y)} : Rect{};
}

unsigned char Existing(const Document& doc, int x, int y) {
    return doc.selection.Empty() ? 0 : doc.SelectionCoverage(x, y);
}

bool ComposeCoverage(Document& doc, Bytes values, SelectionMode mode) {
    if (mode == SelectionMode::Replace) return ApplyCoverage(doc, std::move(values));
    const auto area = doc.layers.CanvasBounds();
    const auto width = doc.layers.Width();
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            auto& incoming = values[std::size_t(y) * width + x];
            const auto prior = Existing(doc, x, y);
            switch (mode) {
            case SelectionMode::Add: incoming = std::max(prior, incoming); break;
            case SelectionMode::Subtract: incoming = static_cast<unsigned char>(std::max(0, prior - incoming)); break;
            case SelectionMode::Intersect: incoming = std::min(prior, incoming); break;
            case SelectionMode::Replace: break;
            }
        }
    }
    return ApplyCoverage(doc, std::move(values), true);
}

void MorphAxis(const Bytes& input, Bytes& output, int count, int length, int lineStride, int pixelStride,
               std::size_t origin, int radius, bool expand) {
    std::deque<int> window;
    for (int line = 0; line < count; ++line) {
        window.clear();
        const auto start = origin + std::size_t(line) * lineStride;
        auto index = [&](int p) { return start + std::size_t(p) * pixelStride; };
        for (int p = 0, next = 0; p < length; ++p) {
            while (!window.empty() && window.front() < p - radius) window.pop_front();
            for (; next < length && next <= p + radius; ++next) {
                const auto value = input[index(next)];
                while (!window.empty() && (expand ? input[index(window.back())] <= value
                                                  : input[index(window.back())] >= value))
                    window.pop_back();
                window.push_back(next);
            }
            output[index(p)] = !expand && (p - radius < 0 || p + radius >= length) ?
                0 : input[index(window.front())];
        }
    }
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

bool SelectRectangle(Document& doc, Rect bounds, SelectionMode mode) {
    const auto area = ClipToVisible(doc, bounds);
    if (mode == SelectionMode::Replace) return SetSelection(doc, area);
    const auto width = doc.layers.Width();
    Bytes coverage(std::size_t(width) * doc.layers.Height());
    for (int y = area.y; y < area.y + area.h; ++y)
        std::fill_n(coverage.data() + std::size_t(y) * width + area.x, area.w, 255);
    return ComposeCoverage(doc, std::move(coverage), mode);
}

bool SelectEllipse(Document& doc, Rect bounds, SelectionMode mode) {
    const auto area = ClipToVisible(doc, bounds);
    if (area.Empty()) return false;
    const auto width = doc.layers.Width();
    Bytes coverage(std::size_t(width) * doc.layers.Height());
    const double rx = bounds.w * .5, ry = bounds.h * .5;
    const double cx = bounds.x + rx, cy = bounds.y + ry;
    for (int y = area.y; y < area.y + area.h; ++y) {
        const double dy = (y + .5 - cy) / ry;
        for (int x = area.x; x < area.x + area.w; ++x) {
            const double dx = (x + .5 - cx) / rx;
            if (dx * dx + dy * dy <= 1) coverage[std::size_t(y) * width + x] = 255;
        }
    }
    return ComposeCoverage(doc, std::move(coverage), mode);
}

bool InvertSelection(Document& doc) {
    if (doc.selection.Empty()) return false;
    const auto width = doc.layers.Width();
    const auto area = doc.layers.CanvasBounds();
    Bytes coverage(std::size_t(width) * doc.layers.Height());
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x)
            coverage[std::size_t(y) * width + x] = static_cast<unsigned char>(255 - Existing(doc, x, y));
    return ApplyCoverage(doc, std::move(coverage), true);
}

bool ResizeSelection(Document& doc, int radius) {
    if (doc.selection.Empty() || !radius || radius < -128 || radius > 128) return false;
    const auto width = doc.layers.Width();
    const auto area = doc.layers.CanvasBounds();
    Bytes input(std::size_t(width) * doc.layers.Height()), intermediate(input.size());
    const auto selected = ClipToVisible(doc, doc.selection);
    for (int y = selected.y; y < selected.y + selected.h; ++y)
        for (int x = selected.x; x < selected.x + selected.w; ++x)
            input[std::size_t(y) * width + x] = Existing(doc, x, y);
    const auto origin = std::size_t(area.y) * width + area.x;
    const int distance = std::abs(radius);
    MorphAxis(input, intermediate, area.h, area.w, width, 1, origin, distance, radius > 0);
    MorphAxis(intermediate, input, area.w, area.h, 1, width, origin, distance, radius > 0);
    return ApplyCoverage(doc, std::move(input), true);
}

bool SelectPolygon(Document& doc, std::span<const std::array<float, 2>> points, SelectionMode mode) {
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
    const auto area = doc.layers.CanvasBounds();
    for (int y = std::max(area.y, int(std::floor(top))); y < std::min(area.y + area.h, int(std::ceil(bottom))); ++y) {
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
            const int left = std::clamp(int(std::ceil(intersections[i] - 0.5f)), area.x, area.x + area.w);
            const int right = std::clamp(int(std::ceil(intersections[i + 1] - 0.5f)), left, area.x + area.w);
            std::fill_n(values.data() + std::size_t(y) * width + left, right - left, 255);
        }
    }
    return ComposeCoverage(doc, std::move(values), mode);
}

bool SelectColor(Document& doc, std::span<const unsigned char> rgba, std::array<unsigned char, 3> color, int tolerance, SelectionMode mode) {
    const auto count = std::size_t(doc.layers.Width()) * doc.layers.Height();
    if (rgba.size() != count * 4 || tolerance < 0 || tolerance > 255) return false;
    Bytes values(count);
    const auto area = doc.layers.CanvasBounds();
    const auto width = doc.layers.Width();
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const auto i = std::size_t(y) * width + x;
            const auto* pixel = rgba.data() + i * 4;
            if (!pixel[3]) continue;
            const int difference = std::max({std::abs(int(pixel[0]) - color[0]), std::abs(int(pixel[1]) - color[1]),
                std::abs(int(pixel[2]) - color[2])});
            if (difference <= tolerance) values[i] = 255;
        }
    }
    return ComposeCoverage(doc, std::move(values), mode);
}

bool FeatherSelection(Document& doc, int radius) {
    const auto area = doc.selection;
    if (area.Empty() || radius < 1 || radius > 128) return false;
    const int width = doc.layers.Width(), height = doc.layers.Height();
    const auto canvas = doc.layers.CanvasBounds();
    const auto selected = ClipToVisible(doc, area);
    Bytes source(std::size_t(canvas.w) * canvas.h), horizontal(source.size());
    for (int y = selected.y; y < selected.y + selected.h; ++y)
        for (int x = selected.x; x < selected.x + selected.w; ++x)
            source[std::size_t(y - canvas.y) * canvas.w + x - canvas.x] = Existing(doc, x, y);
    BlurAxis(source, horizontal, canvas.h, canvas.w, canvas.w, 1, radius);
    BlurAxis(horizontal, source, canvas.w, canvas.h, 1, canvas.w, radius);
    Bytes input(std::size_t(width) * height);
    for (int y = 0; y < canvas.h; ++y)
        std::copy_n(source.data() + std::size_t(y) * canvas.w, canvas.w,
            input.data() + std::size_t(y + canvas.y) * width + canvas.x);
    return ApplyCoverage(doc, std::move(input));
}

} // namespace core::commands
