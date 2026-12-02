#pragma once

#include "core/HistoryManager.h"
#include "core/TransferControl.h"
#include <array>
#include <filesystem>
#include <string_view>

namespace core {

struct ProjectSaveSnapshot {
    std::string name;
    int width, height;
    std::uint64_t revision;
    LayerStackSnapshot layers;
};

class Document {
public:
    static constexpr std::size_t MaxNameBytes = 1024;
    static constexpr int MaxDimension = 8192;
    static constexpr std::size_t MaxPixels = 32ULL * 1024 * 1024;
    static bool ValidDimensions(int width, int height);
    static std::unique_ptr<Document> Create(std::string name, int width, int height,
                                            const std::array<unsigned char, 4>& color, int ppi = LayerStack::DefaultPpi);
    static std::unique_ptr<Document> Open(const std::filesystem::path& path, std::string& error);
    ProjectSaveSnapshot CaptureSaveSnapshot() const;
    static bool WriteSnapshot(const ProjectSaveSnapshot& snapshot, const std::filesystem::path& path,
                              std::string& error, bool replace = true, const TransferCallback& callback = {});
    void RecordSnapshotSave(std::filesystem::path path, std::uint64_t revision);
    bool SaveCopy(const std::filesystem::path& path, std::string& error, bool replace = true) const;
    static std::unique_ptr<Document> Recover(const std::filesystem::path& path, std::string& error);
    bool Save(const std::filesystem::path& path, std::string& error, bool replace = true);

    const std::string& Name() const { return m_Name; }
    const std::filesystem::path& Path() const { return m_Path; }
    bool Dirty() const { return !m_SavedRevision || m_SavedRevision != history.CurrentRevision(); }

    LayerStack layers;
    HistoryManager history;
    Rect selection;
    std::shared_ptr<const Bytes> selectionPixels;
    unsigned char SelectionCoverage(int x, int y) const;

private:
    Document(std::string name, int width, int height);
    static std::unique_ptr<Document> OpenProject(const std::filesystem::path& path);
    std::string m_Name;
    std::filesystem::path m_Path;
    std::uint64_t m_SavedRevision = 0;
};

std::filesystem::path PathFromText(std::string_view text);
std::string PathText(const std::filesystem::path& path);

} // namespace core
