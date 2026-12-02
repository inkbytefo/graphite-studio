#pragma once
#include "core/Document.h"
#include <functional>
#include <span>
#include <string_view>

namespace core::commands {

void Commit(Document& document, const char* action);
bool AddLayer(Document& document, LayerKind kind, std::string name = {});
bool ValidTone(const LayerProperties& props);
struct TonePreset {
    const char* id;
    const char* label;
};
std::span<const TonePreset> TonePresets(LayerKind kind);
bool SetTonePreset(Document& document, std::uint64_t id, std::string_view preset);
bool UpdateLayer(Document& document, std::uint64_t id, const LayerProperties& props,
                 const char* historyLabel = nullptr);
bool SetLayerTransform(Document& document, std::uint64_t id, int x, int y, const AffineTransform& transform);
bool SetCanvasCrop(Document& document, Rect bounds);
bool ResetCanvasCrop(Document& document);
bool SetPrintResolution(Document& document, int ppi);
bool SetSelection(Document& document, Rect bounds);
enum class SelectionMode { Replace, Add, Subtract, Intersect };
inline constexpr const char* SelectionModeNames[]{"Replace", "Add", "Subtract", "Intersect"};
bool SelectRectangle(Document& document, Rect bounds, SelectionMode mode = SelectionMode::Replace);
bool SelectEllipse(Document& document, Rect bounds, SelectionMode mode = SelectionMode::Replace);
bool InvertSelection(Document& document);
bool ResizeSelection(Document& document, int radius); // Positive expands; negative contracts.
bool SelectPolygon(Document& document, std::span<const std::array<float, 2>> points,
                   SelectionMode mode = SelectionMode::Replace);
bool SelectColor(Document& document, std::span<const unsigned char> rgba, std::array<unsigned char, 3> color, int tolerance,
                 SelectionMode mode = SelectionMode::Replace);
bool FeatherSelection(Document& document, int radius);
bool RunBatch(Document& document, const std::string& name, const std::function<bool()>& apply);
bool CanGroupSelection(const Document& document);
bool GroupSelection(Document& document, std::string name = {});
bool Ungroup(Document& document, std::uint64_t id, bool discardEffects = false);
bool Reparent(Document& document, std::uint64_t id, std::uint64_t parent);
bool SetClipping(Document& document, std::uint64_t id, bool clipped);
bool Duplicate(Document& document, std::uint64_t id = 0);
bool DeleteLayer(Document& document, std::uint64_t id = 0);
LayerTreeError MoveLayers(Document& document, std::span<const std::uint64_t> ids, LayerDrop drop);
bool Reorder(Document& document, std::uint64_t id, int target);
bool AddMask(Document& document);
bool RemoveMask(Document& document);
bool InvertMask(Document& document);
bool ClearSelectionPixels(Document& document);
bool CanPaint(const Document& document);
bool CanMergeDown(const Document& document);
bool CanMergeVisible(const Document& document);

} // namespace core::commands
