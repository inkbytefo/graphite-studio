#pragma once

#include "core/HistoryManager.h"
#include <array>
#include <filesystem>
#include <string_view>

namespace core {

class Document {
public:
    static constexpr int MaxDimension = 8192;
    static constexpr std::size_t MaxPixels = 32ULL * 1024 * 1024;
    static bool ValidDimensions(int width, int height);
    static std::unique_ptr<Document> Create(std::string name, int width, int height,
                                            const std::array<unsigned char, 4>& color);
    static std::unique_ptr<Document> Open(const std::filesystem::path& path, std::string& error);
    bool Save(const std::filesystem::path& path, std::string& error, bool replace = true);

    const std::string& Name() const { return m_Name; }
    const std::filesystem::path& Path() const { return m_Path; }
    bool Dirty() const { return !m_SavedRevision || m_SavedRevision != history.CurrentRevision(); }

    LayerStack layers;
    HistoryManager history;
    Rect selection;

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
