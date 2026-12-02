#include "core/Document.h"
#include <algorithm>
#include <utility>

namespace core {

Document::Document(std::string name, int width, int height)
    : layers(width, height), m_Name(std::move(name)) {}

unsigned char Document::SelectionCoverage(int x, int y) const {
    if (selection.Empty()) return 255;
    if (x < selection.x || y < selection.y || x >= selection.x + selection.w || y >= selection.y + selection.h) return 0;
    return selectionPixels ? (*selectionPixels)[std::size_t(y) * layers.Width() + x] : 255;
}

bool Document::ValidDimensions(int width, int height) {
    return width > 0 && height > 0 && width <= MaxDimension && height <= MaxDimension &&
        std::size_t(width) * height <= MaxPixels;
}

std::unique_ptr<Document> Document::Create(std::string name, int width, int height,
                                           const std::array<unsigned char, 4>& color, int ppi) {
    if (!ValidDimensions(width, height) || name.empty() || name.size() > MaxNameBytes) return {};
    auto doc = std::unique_ptr<Document>(new Document(std::move(name), width, height));
    if (!doc->layers.SetResolutionPpi(ppi)) return {};
    Bytes pixels(std::size_t(width) * height * 4);
    for (std::size_t i = 0; i < pixels.size(); i += 4)
        std::copy(color.begin(), color.end(), pixels.begin() + i);
    doc->layers.Insert(0, {"Background"}, std::move(pixels));
    doc->history.Commit(doc->layers, "New document");
    return doc;
}

ProjectSaveSnapshot Document::CaptureSaveSnapshot() const {
    return {m_Name, layers.Width(), layers.Height(), history.CurrentRevision(), layers.Capture()};
}

void Document::RecordSnapshotSave(std::filesystem::path path, std::uint64_t revision) {
    m_Path = std::move(path);
    m_SavedRevision = revision;
}

} // namespace core
