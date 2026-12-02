#pragma once

#include "core/Layer.h"

namespace core {

struct LayerSnapshot {
    std::uint64_t id;
    LayerProperties props;
    RasterSnapshot image, mask;
    bool operator==(const LayerSnapshot&) const = default;
};

struct LayerStackSnapshot {
    std::vector<LayerSnapshot> layers;
    std::uint64_t selected = 0;
    bool editMask = false;
    int resolutionPpi = 96;
};

class LayerStack {
public:
    LayerStack(int width, int height) : m_Width(width), m_Height(height) {}
    static constexpr std::size_t ByteLimit = 256ULL * 1024 * 1024;
    static constexpr int LayerLimit = 256;
    static constexpr int DefaultPpi = 96, MinPpi = 1, MaxPpi = 9600;

    int Width() const { return m_Width; }
    int Height() const { return m_Height; }
    int ResolutionPpi() const { return m_ResolutionPpi; }
    bool SetResolutionPpi(int ppi);
    int Count() const { return static_cast<int>(m_Layers.size()); }
    std::uint64_t Revision() const { return m_Revision; }
    void Touch() { ++m_Revision; }
    Layer* At(int index) const;
    Layer* Find(std::uint64_t id) const;
    int Index(std::uint64_t id) const;
    Layer* Selected() const { return Find(m_Selected); }
    int SelectedIndex() const { return Index(m_Selected); }
    bool EditingMask() const { return m_EditMask && Selected() && Selected()->mask; }
    void Select(std::uint64_t id, bool mask = false);

    Layer* Insert(int index, LayerProperties props, Bytes image = {}, Bytes mask = {});
    Layer* Duplicate();
    bool Remove(int index, bool allowEmpty = false);
    bool Move(std::uint64_t id, int to);
    bool HasCapacity(LayerKind kind, bool mask = false) const;
    bool HasMaskCapacity() const;
    LayerStackSnapshot Capture() const;
    void Restore(const LayerStackSnapshot& snapshot);

private:
    std::size_t RasterBytes() const;
    int m_Width, m_Height;
    std::vector<std::unique_ptr<Layer>> m_Layers;
    std::uint64_t m_Selected = 0, m_NextId = 1, m_Revision = 1;
    bool m_EditMask = false;
    int m_ResolutionPpi = DefaultPpi;
};

} // namespace core
