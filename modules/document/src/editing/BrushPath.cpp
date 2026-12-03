#include "core/BrushPath.h"
#include "core/DocumentCommands.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace core::commands {
namespace {

using Point = std::array<float, 2>;
using Cubic = std::array<Point, 4>;

constexpr float Flatness = 0.125f; // Document pixels.
constexpr int MaxDepth = 16;
constexpr std::size_t MaxSamples = 4096;
constexpr double MaxBrushWork = 100'000'000; // Upper bound on estimated stamp pixel visits.

bool ValidPressure(float pressure) {
    return std::isfinite(pressure) && pressure >= 0 && pressure <= 1;
}

bool ValidPoint(const Point& point) {
    return std::ranges::all_of(point, [](float coordinate) {
        return std::isfinite(coordinate) && std::abs(coordinate) <= BrushPathCoordinateLimit;
    });
}

Point Midpoint(Point a, Point b) {
    return {std::midpoint(a[0], b[0]), std::midpoint(a[1], b[1])};
}

float Distance(Point a, Point b) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

float DistanceToSegment(Point point, Point start, Point end) {
    const float dx = end[0] - start[0], dy = end[1] - start[1];
    const float lengthSquared = dx * dx + dy * dy;
    if (lengthSquared == 0) return Distance(point, start);
    const float t = std::clamp(((point[0] - start[0]) * dx + (point[1] - start[1]) * dy) / lengthSquared,
        0.0f, 1.0f);
    return Distance(point, {std::lerp(start[0], end[0], t), std::lerp(start[1], end[1], t)});
}

bool Flatten(const Cubic& points, int depth, std::vector<BrushPathSample>& result) {
    const auto& [a, b, c, d] = points;
    if (DistanceToSegment(b, a, d) <= Flatness && DistanceToSegment(c, a, d) <= Flatness) {
        if (result.size() >= MaxSamples) return false;
        result.push_back({d[0], d[1], 0});
        return true;
    }
    if (depth >= MaxDepth) return false;
    const auto ab = Midpoint(a, b), bc = Midpoint(b, c), cd = Midpoint(c, d);
    const auto abc = Midpoint(ab, bc), bcd = Midpoint(bc, cd), m = Midpoint(abc, bcd);
    return Flatten({a, ab, abc, m}, depth + 1, result) && Flatten({m, bcd, cd, d}, depth + 1, result);
}

bool WithinBrushBudget(const Layer& layer, const std::vector<BrushPathSample>& samples, const BrushParams& params) {
    if (!std::isfinite(params.size) || !std::isfinite(params.spacing)) return false;
    const auto& props = layer.props;
    const auto toLayer = CanvasToLayer(props.x, props.y, props.affine);
    double length = 0;
    auto last = toLayer.Map(samples.front().x, samples.front().y);
    for (std::size_t i = 1; i < samples.size(); ++i) {
        auto next = toLayer.Map(samples[i].x, samples[i].y);
        length += Distance(last, next);
        last = next;
    }
    const double width = std::clamp(params.size, 1.0f, 500.0f);
    const auto spacing = std::clamp(params.spacing, BrushMinSpacing, BrushMaxSpacing);
    const auto maxStamps = 1 + std::ceil(length / std::max(0.25, width * spacing));
    const auto stampBounds = width + 2;
    return std::isfinite(length) && maxStamps * stampBounds * stampBounds <= MaxBrushWork;
}

} // namespace

std::vector<BrushPathSample> SampleBrushPath(const BrushPath& path) {
    if (!ValidPressure(path.startPressure) || !ValidPressure(path.endPressure) ||
        !std::ranges::all_of(path.points, ValidPoint))
        return {};
    std::vector<BrushPathSample> samples;
    samples.reserve(64);
    samples.push_back({path.points[0][0], path.points[0][1], path.startPressure});
    if (!Flatten(path.points, 0, samples)) return {};

    std::vector<double> length(samples.size(), 0);
    for (std::size_t i = 1; i < samples.size(); ++i)
        length[i] = length[i - 1] + Distance({samples[i - 1].x, samples[i - 1].y}, {samples[i].x, samples[i].y});
    if (length.back() <= 1e-5) return {};
    const auto pressure = [&](double t) {
        constexpr double taper = 0.22;
        if (t < taper) return std::lerp(path.startPressure, 1.0f, static_cast<float>(t / taper));
        if (t > 1 - taper) return std::lerp(1.0f, path.endPressure, static_cast<float>((t - (1 - taper)) / taper));
        return 1.0f;
    };
    // Insert the taper breakpoints into the flattened polyline even for a straight cubic.
    const std::array knots{length.back() * 0.22, length.back() * 0.78};
    std::vector<BrushPathSample> tapered;
    tapered.reserve(samples.size() + knots.size());
    tapered.push_back(samples.front());
    std::size_t nextKnot = 0;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        while (nextKnot < knots.size() && knots[nextKnot] < length[i]) {
            const auto span = length[i] - length[i - 1];
            const auto t = static_cast<float>((knots[nextKnot] - length[i - 1]) / span);
            if (t > 0) tapered.push_back({std::lerp(samples[i - 1].x, samples[i].x, t),
                std::lerp(samples[i - 1].y, samples[i].y, t), 1.0f});
            ++nextKnot;
        }
        auto sample = samples[i];
        sample.pressure = pressure(length[i] / length.back());
        tapered.push_back(sample);
    }
    tapered.back().pressure = path.endPressure;
    return tapered;
}

bool ApplyBrushPath(Document& document, const BrushPath& path, BrushParams params) {
    if (!CanPaint(document)) return false;
    const auto samples = SampleBrushPath(path);
    if (samples.empty() || !WithinBrushBudget(*document.layers.Selected(), samples, params)) return false;

    params.smoothing = 0;
    BrushEngine brush;
    const auto& first = samples.front();
    if (!brush.Begin(document, params, first.x, first.y, first.pressure)) return false;
    for (std::size_t i = 1; i < samples.size(); ++i)
        brush.Continue(samples[i].x, samples[i].y, samples[i].pressure);
    brush.End();
    return true;
}

} // namespace core::commands
