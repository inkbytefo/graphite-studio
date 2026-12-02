#pragma once
#include <filesystem>

namespace core {

class StagedFile {
public:
    explicit StagedFile(const std::filesystem::path& destination);
    ~StagedFile();
    StagedFile(const StagedFile&) = delete;
    StagedFile& operator=(const StagedFile&) = delete;

    std::filesystem::path Temporary() const;
    void Publish(bool replace) const;

private:
    std::filesystem::path m_Destination;
    std::filesystem::path m_Directory;
};

} // namespace core
