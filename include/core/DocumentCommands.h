#pragma once
#include "core/Document.h"

namespace core::commands {

void Commit(Document& document, const char* action);
bool AddLayer(Document& document, LayerKind kind);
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
