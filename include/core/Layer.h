#pragma once

#include "core/GLWrappers.h"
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
    Raster(int width, int height, int channels, Bytes pixels = {});
    Raster(const Raster&) = delete;
    Raster& operator=(const Raster&) = delete;

    const Bytes& Pixels() const { return m_Pixels; }
    Bytes& Pixels() { return m_Pixels; }
    int Channels() const { return m_Channels; }
    void Changed(Rect bounds);
    GLuint Texture() const;
    RasterSnapshot Capture() const;
    void Restore(const RasterSnapshot& snapshot);

private:
    Rect TileBounds(int index) const;
    void Upload(Rect bounds) const;

    int m_Width, m_Height, m_Channels, m_Columns, m_Rows;
    Bytes m_Pixels;
    mutable GLTexture m_Texture;
    mutable Rect m_UploadDirty;
    mutable std::vector<bool> m_HistoryDirty;
    mutable RasterSnapshot m_Snapshot;
};

enum class BlendMode { Normal, Multiply, Screen, Overlay, SoftLight, Difference, Count };
inline constexpr const char* kBlendNames[] = {"Normal", "Multiply", "Screen", "Overlay", "Soft Light", "Difference"};

enum class LayerKind { Raster, BrightnessContrast, Levels };
const char* LayerKindName(LayerKind kind);

struct LayerProperties {
    std::string name;
    LayerKind kind = LayerKind::Raster;
    float opacity = 1.0f;
    BlendMode blend = BlendMode::Normal;
    bool visible = true;
    bool locked = false;
    int x = 0, y = 0;
    float brightness = 0.0f, contrast = 0.0f;
    float blackPoint = 0.0f, whitePoint = 1.0f, gamma = 1.0f;
    bool operator==(const LayerProperties&) const = default;
};

struct Layer {
    std::uint64_t id = 0;
    LayerProperties props;
    std::unique_ptr<Raster> image;
    std::unique_ptr<Raster> mask;
};

} // namespace core
