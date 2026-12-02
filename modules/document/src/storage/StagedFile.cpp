#include "core/StagedFile.h"
#include <random>
#include <stdexcept>

namespace core {

StagedFile::StagedFile(const std::filesystem::path& destination) : m_Destination(destination) {
    const auto parent = destination.parent_path().empty() ? std::filesystem::path(".") : destination.parent_path();
    std::random_device random;
    for (int attempt = 0; attempt < 16; ++attempt) {
        auto candidate = parent / (".graphite-save-" + std::to_string(random()));
        if (std::filesystem::create_directory(candidate)) {
            m_Directory = std::move(candidate);
            return;
        }
    }
    throw std::runtime_error("Could not stage the output file.");
}

StagedFile::~StagedFile() {
    std::error_code ignored;
    std::filesystem::remove_all(m_Directory, ignored);
}

std::filesystem::path StagedFile::Temporary() const {
    return m_Directory / m_Destination.filename();
}

void StagedFile::Publish(bool replace) const {
    if (replace) std::filesystem::rename(Temporary(), m_Destination);
    else std::filesystem::create_hard_link(Temporary(), m_Destination);
}

} // namespace core
