#pragma once

#include "core/Vector.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace core {

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const Rect&) const = default;
    bool Empty() const { return w <= 0 || h <= 0; }
};

Rect Intersect(Rect a, Rect b);
Rect Unite(Rect a, Rect b);

using Bytes = std::vector<unsigned char>;
using RasterTile = std::shared_ptr<const Bytes>;
using RasterSnapshot = std::shared_ptr<const std::vector<RasterTile>>;

class Raster {
public:
    static constexpr int TileSize = 64;
    Raster(int width, int height, int channels, Bytes pixels = {});
    Raster(const Raster&) = delete;
    Raster& operator=(const Raster&) = delete;

    const Bytes& Pixels() const { return m_Pixels; }
    Bytes& Pixels() { return m_Pixels; }
    int Channels() const { return m_Channels; }
    void Changed(Rect bounds);
    bool HasCoverage() const;
    int Width() const { return m_Width; }
    int Height() const { return m_Height; }
    std::uint64_t Revision() const { return m_Revision; }
    Rect ChangesSince(std::uint64_t revision) const;
    std::weak_ptr<const int> Lifetime() const { return m_Lifetime; }
    RasterSnapshot Capture() const;
    void Restore(const RasterSnapshot& snapshot);

private:
    Rect TileBounds(int index) const;

    int m_Width, m_Height, m_Channels, m_Columns, m_Rows;
    Bytes m_Pixels;
    void RecordChange(Rect rect);
    // Bounded journal: readers that missed the window refresh in full.
    const std::shared_ptr<const int> m_Lifetime = std::make_shared<const int>(0);
    std::array<Rect, 32> m_Changes{};
    std::uint64_t m_Revision = 0;
    mutable std::vector<bool> m_HistoryDirty;
    mutable std::vector<std::int8_t> m_TileCoverage;
    mutable RasterSnapshot m_Snapshot;
};

enum class BlendMode { Normal, Multiply, Screen, Overlay, SoftLight, Difference, Count };
inline constexpr const char* kBlendNames[] = {"Normal", "Multiply", "Screen", "Overlay", "Soft Light", "Difference"};

enum class LayerKind { Raster, BrightnessContrast, Levels, Curves, BlackWhite, Group, HueSaturation, Vector };
inline constexpr int MaxCurvePoints = 16;
using CurvePoint = std::array<float, 2>;
using ToneCurve = std::vector<CurvePoint>;
inline const ToneCurve IdentityToneCurve{{0.0f, 0.0f}, {1.0f, 1.0f}};
inline constexpr std::array<float, 3> DefaultChannelMix{0.2126f, 0.7152f, 0.0722f};
const char* LayerKindName(LayerKind kind);

// Pixel-edge coordinates: positive angles rotate clockwise on screen (y down).
struct AffineTransform {
    static constexpr float MinScale = .1f, MaxScale = 10.0f;
    float scaleX = 1, scaleY = 1, degrees = 0, pivotX = 0, pivotY = 0;
    bool operator==(const AffineTransform&) const = default;
};

struct PixelMap {
    // Two affine rows. Inverse maps document edges to layer-local edges.
    std::array<float, 3> x{1, 0, 0}, y{0, 1, 0};
    std::array<float, 2> Map(float u, float v) const {
        return {x[0] * u + x[1] * v + x[2], y[0] * u + y[1] * v + y[2]};
    }
    std::array<int, 2> Pixel(int u, int v) const;
    Rect Bounds(Rect box) const;
};

bool ValidAffine(const AffineTransform& transform);
PixelMap LayerToCanvas(int x, int y, const AffineTransform& transform);
PixelMap CanvasToLayer(int x, int y, const AffineTransform& transform);

struct LayerProperties {
    std::string name;
    LayerKind kind = LayerKind::Raster;
    float opacity = 1.0f;
    BlendMode blend = BlendMode::Normal;
    bool visible = true;
    bool locked = false;
    std::uint64_t parent = 0;
    bool clipped = false;
    int x = 0, y = 0;
    AffineTransform affine;
    float brightness = 0.0f, contrast = 0.0f;
    float blackPoint = 0.0f, whitePoint = 1.0f, gamma = 1.0f;
    ToneCurve curve = IdentityToneCurve;
    std::array<ToneCurve, 3> channelCurves{IdentityToneCurve, IdentityToneCurve, IdentityToneCurve};
    float hue = 0.0f, saturation = 0.0f;
    std::array<float, 3> mix = DefaultChannelMix;
    std::shared_ptr<const VectorArtwork> vectors;
    bool operator==(const LayerProperties&) const = default;
};

struct Layer {
    std::uint64_t id = 0;
    LayerProperties props;
    std::unique_ptr<Raster> image;
    std::unique_ptr<Raster> mask;
};

} // namespace core
