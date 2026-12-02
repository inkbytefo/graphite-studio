#include "gui/RecentProjects.h"
#include "render2d/Compositor.h"
#include "core/Image.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <string_view>

namespace gui {
namespace {
constexpr std::string_view Signature = "GRAPHITE-RECENT 1";
constexpr int ThumbnailSize = 480;
constexpr std::size_t Limit = 3;
constexpr std::size_t ByteLimit = 1024 * 1024;
}

void RecentProjects::Load(std::filesystem::path file) {
    m_File = std::move(file);
    m_Entries.clear();
    std::error_code error;
    if (std::filesystem::file_size(m_File, error) > Limit * (ByteLimit + 8192) || error) return;
    std::ifstream in(m_File, std::ios::binary);
    std::string signature;
    if (!std::getline(in, signature) || signature != Signature) return;
    for (std::size_t i = 0; i < Limit; ++i) {
        std::string path;
        std::size_t bytes = 0;
        if (!(in >> std::quoted(path) >> bytes) || path.empty() || path.size() > 4096 ||
            bytes > ByteLimit || in.get() != '\n') break;
        RecentProject entry;
        if (path.find('\0') != std::string::npos) break;
        try {
            entry.path = core::PathFromText(path);
        } catch (const std::filesystem::filesystem_error&) {
            break;
        }
        if (!entry.path.is_absolute()) break;
        entry.encodedThumbnail.resize(bytes);
        if (bytes && !in.read(reinterpret_cast<char*>(entry.encodedThumbnail.data()), bytes)) break;
        if (in.get() != '\n') break;
        core::Image decoded;
        if (bytes && decoded.LoadFromMemory(entry.encodedThumbnail, ThumbnailSize)) {
            entry.width = decoded.GetWidth();
            entry.height = decoded.GetHeight();
            entry.thumbnail = std::make_unique<core::Raster>(entry.width, entry.height, 4, decoded.TakePixels());
        } else entry.encodedThumbnail.clear();
        m_Entries.push_back(std::move(entry));
    }
}

void RecentProjects::Remember(const std::filesystem::path& path, const core::LayerStack& layers, render2d::Compositor& compositor) {
    std::error_code error;
    const auto absolute = std::filesystem::weakly_canonical(path, error);
    if (error || !absolute.is_absolute() || core::PathText(absolute).size() > 4096) return;
    auto existing = std::find_if(m_Entries.begin(), m_Entries.end(), [&](const auto& entry) { return entry.path == absolute; });
    RecentProject entry;
    if (existing != m_Entries.end()) {
        entry = std::move(*existing);
        m_Entries.erase(existing);
    } else entry.path = absolute;

    auto preview = compositor.ReadPreview(layers, ThumbnailSize, render2d::PreviewFilter::Linear);
    if (!preview.pixels.empty()) {
        core::Image image(preview.width, preview.height, 4);
        std::copy(preview.pixels.begin(), preview.pixels.end(), image.GetPixels());
        auto encoded = image.EncodePng();
        if (!encoded.empty() && encoded.size() <= ByteLimit) {
            entry.width = preview.width;
            entry.height = preview.height;
            entry.thumbnail = std::make_unique<core::Raster>(preview.width, preview.height, 4, std::move(preview.pixels));
            entry.encodedThumbnail = std::move(encoded);
        }
    }
    m_Entries.insert(m_Entries.begin(), std::move(entry));
    if (m_Entries.size() > Limit) m_Entries.pop_back();
    Save();
}

void RecentProjects::Save() const {
    if (m_File.empty()) return;
    try {
        const core::StagedFile staged(m_File);
        std::ofstream out(staged.Temporary(), std::ios::binary);
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out << Signature << '\n';
        for (const auto& entry : m_Entries) {
            out << std::quoted(core::PathText(entry.path)) << ' ' << entry.encodedThumbnail.size() << '\n';
            if (!entry.encodedThumbnail.empty()) {
                out.write(reinterpret_cast<const char*>(entry.encodedThumbnail.data()), entry.encodedThumbnail.size());
            }
            out.put('\n');
        }
        out.close();
        staged.Publish(true);
    } catch (const std::exception&) {
        // The recent list is a cache. A failed write must not fail document save or open.
    }
}

} // namespace gui
