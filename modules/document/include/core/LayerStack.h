#pragma once

#include "core/Layer.h"
#include <span>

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
    std::vector<std::uint64_t> multiSelection;
    Rect crop;
};

enum class LayerPlacement { Below, Above, Into };
struct LayerDrop {
    std::uint64_t target = 0; // Zero is the root only for Into.
    LayerPlacement placement = LayerPlacement::Into;
};
enum class LayerTreeError { None, InvalidTarget, Locked, DepthLimit, ClippingChain, Capacity, LastLayer, NoChange };
const char* LayerTreeMessage(LayerTreeError error);

class LayerStack {
public:
    LayerStack(int width, int height) : m_Width(width), m_Height(height) {}
    static constexpr std::size_t ByteLimit = 256ULL * 1024 * 1024;
    static constexpr int LayerLimit = 256, MaxGroupDepth = 4;
    static constexpr int DefaultPpi = 96, MinPpi = 1, MaxPpi = 9600;

    int Width() const { return m_Width; }
    int Height() const { return m_Height; }
    Rect SourceBounds() const { return {0, 0, m_Width, m_Height}; }
    Rect CanvasBounds() const { return m_Crop.Empty() ? SourceBounds() : m_Crop; }
    bool SetCanvasBounds(Rect bounds);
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
    bool SelectMany(std::span<const std::uint64_t> ids);
    const std::vector<std::uint64_t>& MultiSelected() const { return m_MultiSelected; }
    std::uint64_t SelectionRevision() const { return m_SelectionRevision; }

    std::vector<int> Children(std::uint64_t parent) const;
    int Depth(std::uint64_t id) const;
    int SubtreeDepth(std::uint64_t id) const;
    bool Ungroup(std::uint64_t id);
    int Sibling(std::uint64_t id, int direction) const;
    bool CanReparent(std::uint64_t id, std::uint64_t parent) const;
    bool SetParent(std::uint64_t id, std::uint64_t parent);

    Layer* Insert(int index, LayerProperties props, Bytes image = {}, Bytes mask = {});
    LayerTreeError ValidateDuplicate(std::uint64_t id) const;
    LayerTreeError ValidateDelete(std::uint64_t id) const;
    LayerTreeError ValidateMove(std::span<const std::uint64_t> ids, LayerDrop drop) const;
    Layer* DuplicateSubtree(std::uint64_t id);
    bool DeleteSubtree(std::uint64_t id);
    bool ReplaceRendered(std::span<const std::uint64_t> sources, std::uint64_t anchor, LayerProperties props, Bytes pixels);
    LayerTreeError MoveSubtrees(std::span<const std::uint64_t> ids, LayerDrop drop);
    bool Remove(int index, bool allowEmpty = false);
    bool HasCapacity(LayerKind kind, bool mask = false) const;
    bool HasMaskCapacity() const;
    bool WithinStorageBudget() const { return StorageBytes() <= ByteLimit; }
    LayerStackSnapshot Capture() const;
    void Restore(const LayerStackSnapshot& snapshot);

private:
    std::size_t StorageBytes() const;
    int m_Width, m_Height;
    Rect m_Crop;
    std::vector<std::unique_ptr<Layer>> m_Layers;
    std::uint64_t m_Selected = 0, m_NextId = 1, m_Revision = 1;
    bool m_EditMask = false;
    int m_ResolutionPpi = DefaultPpi;
    std::vector<std::uint64_t> m_MultiSelected;
    std::uint64_t m_SelectionRevision = 1;
};

} // namespace core
