#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace core {

enum class BrushTexturePreset { Grain, Dry };

// Immutable grayscale brush stamp. The sample covers [-1,1] on each axis,
// with (-1,-1) at its upper left. Samples outside the stamp have no coverage.
class BrushTipTexture {
public:
    static constexpr int MaxSide = 1024;
    static constexpr std::uintmax_t MaxEncodedBytes = 8ULL * 1024 * 1024;

    float Coverage(float u, float v) const noexcept;
    int Width() const noexcept { return m_Width; }
    int Height() const noexcept { return m_Height; }
    std::span<const unsigned char> Samples() const noexcept { return m_Coverage; }
    static std::shared_ptr<const BrushTipTexture> FromCoverage(int width, int height,
                                                               std::vector<unsigned char> coverage);

private:
    BrushTipTexture(int width, int height, std::vector<unsigned char> coverage);

    int m_Width;
    int m_Height;
    std::vector<unsigned char> m_Coverage;
};

std::shared_ptr<const BrushTipTexture> BuiltInBrushTipTexture(BrushTexturePreset preset);
// Black deposits ink, white is empty, and source alpha multiplies coverage.
// On failure returns null and sets error, leaving any prior tip to the caller.
std::shared_ptr<const BrushTipTexture> LoadBrushTipTexture(const std::filesystem::path& path, std::string& error);

} // namespace core
