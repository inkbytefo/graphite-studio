#pragma once
#include "core/Document.h"
#include <functional>

namespace core::commands {

void Commit(Document& document, const char* action);
bool AddLayer(Document& document, LayerKind kind, std::string name = {});
bool UpdateLayer(Document& document, std::uint64_t id, const LayerProperties& props,
                 const char* historyLabel = nullptr);
bool SetSelection(Document& document, Rect bounds);
bool RunBatch(Document& document, const std::string& name, const std::function<bool()>& apply);
bool Duplicate(Document& document);
bool DeleteLayer(Document& document);
bool Reorder(Document& document, std::uint64_t id, int target);
bool AddMask(Document& document);
bool RemoveMask(Document& document);
bool InvertMask(Document& document);
bool ClearSelectionPixels(Document& document);
bool CanPaint(const Document& document);
bool CanMergeDown(const Document& document);
bool CanMergeVisible(const Document& document);

} // namespace core::commands
