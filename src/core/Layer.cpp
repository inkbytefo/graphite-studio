#include "core/Layer.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace core {
namespace {
constexpr float PivotLimit = 8192.0f;
std::array<float, 2> Basis(float degrees) {
    if (degrees == 0) return {1, 0};
    if (degrees == 90) return {0, 1};
    if (degrees == -90) return {0, -1};
    if (degrees == 180 || degrees == -180) return {-1, 0};
    const float radians = degrees * 0.01745329251994329577f;
    return {std::cos(radians), std::sin(radians)};
}
}

bool ValidAffine(const AffineTransform& t) {
    const auto scale = [](float x) {
        return std::abs(x) >= AffineTransform::MinScale && std::abs(x) <= AffineTransform::MaxScale;
    };
    return scale(t.scaleX) && scale(t.scaleY) && std::abs(t.degrees) <= 180 &&
        std::abs(t.pivotX) <= PivotLimit && std::abs(t.pivotY) <= PivotLimit;
}

PixelMap LayerToCanvas(int x, int y, const AffineTransform& t) {
    const auto [c, s] = Basis(t.degrees);
    const float a = c * t.scaleX, b = -s * t.scaleY, d = s * t.scaleX, e = c * t.scaleY;
    return {{a, b, x + t.pivotX - a * t.pivotX - b * t.pivotY},
        {d, e, y + t.pivotY - d * t.pivotX - e * t.pivotY}};
}

PixelMap CanvasToLayer(int x, int y, const AffineTransform& t) {
    const auto [c, s] = Basis(t.degrees);
    const float a = c / t.scaleX, b = s / t.scaleX, d = -s / t.scaleY, e = c / t.scaleY;
    const float u = x + t.pivotX, v = y + t.pivotY;
    return {{a, b, t.pivotX - a * u - b * v}, {d, e, t.pivotY - d * u - e * v}};
}

std::array<int, 2> PixelMap::Pixel(int u, int v) const {
    const auto [a, b] = Map(u + .5f, v + .5f);
    return {static_cast<int>(std::floor(a)), static_cast<int>(std::floor(b))};
}

Rect PixelMap::Bounds(Rect box) const {
    if (box.Empty()) return {};
    const auto a = Map(box.x, box.y), b = Map(box.x + box.w, box.y);
    const auto c = Map(box.x, box.y + box.h), d = Map(box.x + box.w, box.y + box.h);
    const int left = static_cast<int>(std::floor(std::min({a[0], b[0], c[0], d[0]})));
    const int right = static_cast<int>(std::ceil(std::max({a[0], b[0], c[0], d[0]})));
    const int top = static_cast<int>(std::floor(std::min({a[1], b[1], c[1], d[1]})));
    const int bottom = static_cast<int>(std::ceil(std::max({a[1], b[1], c[1], d[1]})));
    return {left, top, right - left, bottom - top};
}

namespace {
constexpr int TileSize = 64;
}

const char* LayerKindName(LayerKind kind) {
    switch (kind) {
    case LayerKind::Raster: return "Raster";
    case LayerKind::BrightnessContrast: return "Brightness / Contrast";
    case LayerKind::Levels: return "Levels";
    case LayerKind::Curves: return "Curves";
    case LayerKind::BlackWhite: return "Black & White";
    case LayerKind::Group: return "Group";
    case LayerKind::HueSaturation: return "Hue / Saturation";
    }
    return "Unknown";
}

Rect Intersect(Rect a, Rect b) {
    const int x = std::max(a.x, b.x);
    const int y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.w, b.x + b.w) - x),
                 std::max(0, std::min(a.y + a.h, b.y + b.h) - y)};
}

Rect Unite(Rect a, Rect b) {
    if (a.Empty()) return b;
    if (b.Empty()) return a;
    const int x = std::min(a.x, b.x);
    const int y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.w, b.x + b.w) - x, std::max(a.y + a.h, b.y + b.h) - y};
}

Raster::Raster(int width, int height, int channels, Bytes pixels)
    : m_Width(width), m_Height(height), m_Channels(channels),
      m_Columns((width + TileSize - 1) / TileSize), m_Rows((height + TileSize - 1) / TileSize),
      m_Pixels(std::move(pixels)), m_UploadDirty{0, 0, width, height},
      m_HistoryDirty(m_Columns * m_Rows, true), m_TileCoverage(m_Columns * m_Rows, -1) {
    const auto size = static_cast<std::size_t>(width) * height * channels;
    if (m_Pixels.empty()) {
        m_Pixels.resize(size);
        std::fill(m_TileCoverage.begin(), m_TileCoverage.end(), 0);
    }
    if (m_Pixels.size() != size) throw std::invalid_argument("Invalid raster size");
}

Rect Raster::TileBounds(int index) const {
    const int x = (index % m_Columns) * TileSize;
    const int y = (index / m_Columns) * TileSize;
    return {x, y, std::min(TileSize, m_Width - x), std::min(TileSize, m_Height - y)};
}

void Raster::Changed(Rect bounds) {
    bounds = Intersect(bounds, {0, 0, m_Width, m_Height});
    if (bounds.Empty()) return;
    m_UploadDirty = Unite(m_UploadDirty, bounds);
    for (int y = bounds.y / TileSize; y <= (bounds.y + bounds.h - 1) / TileSize; ++y) {
        for (int x = bounds.x / TileSize; x <= (bounds.x + bounds.w - 1) / TileSize; ++x) {
            const int index = y * m_Columns + x;
            m_HistoryDirty[index] = true;
            m_TileCoverage[index] = -1;
        }
    }
}

bool Raster::HasCoverage() const {
    if (std::find(m_TileCoverage.begin(), m_TileCoverage.end(), 1) != m_TileCoverage.end()) return true;
    for (int index = 0; index < m_Columns * m_Rows; ++index) {
        if (m_TileCoverage[index] == 0) continue;
        const auto tile = TileBounds(index);
        for (int y = tile.y; y < tile.y + tile.h; ++y) {
            const auto* row = m_Pixels.data() + (std::size_t(y) * m_Width + tile.x) * m_Channels + m_Channels - 1;
            for (int x = 0; x < tile.w; ++x) {
                if (row[x * m_Channels]) {
                    m_TileCoverage[index] = 1;
                    return true;
                }
            }
        }
        m_TileCoverage[index] = 0;
    }
    return false;
}

GLuint Raster::Texture() const {
    if (!m_Texture.GetId()) {
        m_Texture.Create(GL_TEXTURE_2D);
        m_Texture.AllocateStorage2D(1, m_Channels == 1 ? GL_R8 : GL_RGBA8, m_Width, m_Height);
        m_Texture.SetParameteri(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        m_Texture.SetParameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        m_Texture.SetParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_Texture.SetParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (m_Channels == 1) {
            m_Texture.SetParameteri(GL_TEXTURE_SWIZZLE_G, GL_RED);
            m_Texture.SetParameteri(GL_TEXTURE_SWIZZLE_B, GL_RED);
        }
    }
    if (!m_UploadDirty.Empty()) {
        Upload(m_UploadDirty);
        m_UploadDirty = {};
    }
    return m_Texture.GetId();
}

void Raster::Upload(Rect bounds) const {
    GLint alignment, rowLength, buffer;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rowLength);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, m_Width);
    m_Texture.UploadSubImage2D(0, bounds.x, bounds.y, bounds.w, bounds.h,
        m_Channels == 1 ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE,
        m_Pixels.data() + (static_cast<std::size_t>(bounds.y) * m_Width + bounds.x) * m_Channels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffer);
}

RasterSnapshot Raster::Capture() const {
    if (m_Snapshot && std::none_of(m_HistoryDirty.begin(), m_HistoryDirty.end(), [](bool dirty) { return dirty; }))
        return m_Snapshot;
    auto next = m_Snapshot ? std::make_shared<std::vector<RasterTile>>(*m_Snapshot)
                           : std::make_shared<std::vector<RasterTile>>(m_Columns * m_Rows);
    bool changed = !m_Snapshot;
    for (int index = 0; index < m_Columns * m_Rows; ++index) {
        if (!m_HistoryDirty[index]) continue;
        const Rect rect = TileBounds(index);
        auto tile = std::make_shared<Bytes>(rect.w * rect.h * m_Channels);
        const int rowBytes = rect.w * m_Channels;
        for (int y = 0; y < rect.h; ++y) {
            const auto offset = (static_cast<std::size_t>(rect.y + y) * m_Width + rect.x) * m_Channels;
            std::copy_n(m_Pixels.data() + offset, rowBytes, tile->data() + y * rowBytes);
        }
        if (!(*next)[index] || *(*next)[index] != *tile) {
            (*next)[index] = std::move(tile);
            changed = true;
        }
        m_HistoryDirty[index] = false;
    }
    if (changed) m_Snapshot = std::move(next);
    return m_Snapshot;
}

void Raster::Restore(const RasterSnapshot& snapshot) {
    for (int index = 0; index < m_Columns * m_Rows; ++index) {
        if (m_Snapshot && (*m_Snapshot)[index] == (*snapshot)[index] && !m_HistoryDirty[index]) continue;
        const Rect rect = TileBounds(index);
        const auto& tile = *(*snapshot)[index];
        const int rowBytes = rect.w * m_Channels;
        for (int y = 0; y < rect.h; ++y) {
            const auto offset = (static_cast<std::size_t>(rect.y + y) * m_Width + rect.x) * m_Channels;
            std::copy_n(tile.data() + y * rowBytes, rowBytes, m_Pixels.data() + offset);
        }
        m_UploadDirty = Unite(m_UploadDirty, rect);
        m_HistoryDirty[index] = false;
        m_TileCoverage[index] = -1;
    }
    m_Snapshot = snapshot;
}

} // namespace core
