#pragma once

#include "core/Layer.h"
#include <filesystem>
#include <span>

namespace core { class LayerStack; }
namespace render2d { class Compositor; }

namespace gui {

struct RecentProject {
    std::filesystem::path path;
    int width = 0, height = 0;
    std::unique_ptr<core::Raster> thumbnail;
    core::Bytes encodedThumbnail;
};

class RecentProjects {
public:
    void Load(std::filesystem::path file);
    void Remember(const std::filesystem::path& path, const core::LayerStack& layers, render2d::Compositor& compositor);
    std::span<const RecentProject> Entries() const { return m_Entries; }

private:
    void Save() const;
    std::filesystem::path m_File;
    std::vector<RecentProject> m_Entries;
};

} // namespace gui
