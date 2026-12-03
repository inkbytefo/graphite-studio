#include "core/BrushTipTexture.h"
#include "core/Image.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <utility>

namespace core {
namespace {
constexpr int PresetSide = 64;

float Noise(int x, int y, std::uint32_t salt) {
    std::uint32_t hash = std::uint32_t(x) * 0x9E3779B9u ^ std::uint32_t(y) * 0x85EBCA77u ^ salt;
    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    hash *= 0x846CA68Bu;
    hash ^= hash >> 16;
    return float(hash >> 24) / 255.0f;
}

std::vector<unsigned char> Generate(BrushTexturePreset kind) {
    std::vector<unsigned char> coverage(PresetSide * PresetSide);
    for (int y = 0; y < PresetSide; ++y) {
        for (int x = 0; x < PresetSide; ++x) {
            const float u = 2.0f * x / (PresetSide - 1) - 1.0f;
            const float v = 2.0f * y / (PresetSide - 1) - 1.0f;
            const float paper = Noise(x, y, 0x152DA9A1u);
            const float clusters = Noise(x / 4, y / 4, 0x8C5AC129u);
            float value;
            if (kind == BrushTexturePreset::Grain) {
                const float edge = std::clamp((1.0f - u * u - v * v) * 5.5f, 0.0f, 1.0f);
                value = edge * (0.20f + paper * 0.60f + clusters * 0.20f);
            } else {
                const float edge = std::clamp((1.0f - u * u * 1.14f - v * v * 1.83f) * 4.0f, 0.0f, 1.0f);
                const float bristles = Noise(x / 11, y, 0xC191DE91u);
                const float gap = Noise(x / 6, y / 3, 0x3DF3AE02u) > 0.32f ? 1.0f : 0.35f;
                value = edge * (0.06f + 0.68f * bristles + 0.21f * paper) * gap;
            }
            coverage[std::size_t(y) * PresetSide + x] =
                static_cast<unsigned char>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        }
    }
    return coverage;
}
} // namespace

BrushTipTexture::BrushTipTexture(int width, int height, std::vector<unsigned char> coverage)
    : m_Width(width), m_Height(height), m_Coverage(std::move(coverage)) {}

std::shared_ptr<const BrushTipTexture> BrushTipTexture::FromCoverage(int width, int height,
                                                                     std::vector<unsigned char> coverage) {
    if (width <= 0 || height <= 0 || width > MaxSide || height > MaxSide ||
        coverage.size() != std::size_t(width) * height) return {};
    return std::shared_ptr<const BrushTipTexture>(new BrushTipTexture(width, height, std::move(coverage)));
}

float BrushTipTexture::Coverage(float u, float v) const noexcept {
    // The conjunction also rejects NaN and infinite coordinates.
    if (!(u >= -1.0f && u <= 1.0f && v >= -1.0f && v <= 1.0f)) return 0.0f;
    const float x = (u + 1.0f) * 0.5f * (m_Width - 1);
    const float y = (v + 1.0f) * 0.5f * (m_Height - 1);
    const int x0 = static_cast<int>(x), y0 = static_cast<int>(y);
    const int x1 = std::min(x0 + 1, m_Width - 1), y1 = std::min(y0 + 1, m_Height - 1);
    const auto* top = m_Coverage.data() + std::size_t(y0) * m_Width;
    const auto* bottom = m_Coverage.data() + std::size_t(y1) * m_Width;
    return std::lerp(std::lerp(float(top[x0]), float(top[x1]), x - x0),
        std::lerp(float(bottom[x0]), float(bottom[x1]), x - x0), y - y0) / 255.0f;
}

std::shared_ptr<const BrushTipTexture> BuiltInBrushTipTexture(BrushTexturePreset preset) {
    switch (preset) {
    case BrushTexturePreset::Grain: {
        static const auto texture = BrushTipTexture::FromCoverage(
            PresetSide, PresetSide, Generate(BrushTexturePreset::Grain));
        return texture;
    }
    case BrushTexturePreset::Dry: {
        static const auto texture = BrushTipTexture::FromCoverage(
            PresetSide, PresetSide, Generate(BrushTexturePreset::Dry));
        return texture;
    }
    }
    return {};
}

std::shared_ptr<const BrushTipTexture> LoadBrushTipTexture(const std::filesystem::path& path, std::string& error) {
    try {
        std::error_code code;
        if (!std::filesystem::is_regular_file(path, code) || code) {
            error = "Choose an existing local brush tip image.";
            return {};
        }
        const auto bytes = std::filesystem::file_size(path, code);
        if (code || bytes == 0 || bytes > BrushTipTexture::MaxEncodedBytes) {
            error = "Brush tip files must be between 1 byte and 8 MiB.";
            return {};
        }
        std::vector<unsigned char> encoded(static_cast<std::size_t>(bytes));
        std::ifstream input(path, std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(encoded.data()), static_cast<std::streamsize>(encoded.size()))) {
            error = "Could not read the brush tip image.";
            return {};
        }
        Image image;
        if (!image.LoadFromMemory(encoded, BrushTipTexture::MaxSide) ||
            image.GetWidth() > BrushTipTexture::MaxSide || image.GetHeight() > BrushTipTexture::MaxSide) {
            error = "Could not decode the brush tip. Use a supported image up to 1024 px per side.";
            return {};
        }
        const int width = image.GetWidth(), height = image.GetHeight();
        std::vector<unsigned char> coverage(std::size_t(width) * height);
        const auto* pixels = image.GetPixels();
        for (auto& sample : coverage) {
            const unsigned luma = (54u * pixels[0] + 183u * pixels[1] + 19u * pixels[2] + 128u) >> 8;
            sample = static_cast<unsigned char>(((255u - luma) * pixels[3] + 127u) / 255u);
            pixels += 4;
        }
        auto result = BrushTipTexture::FromCoverage(width, height, std::move(coverage));
        error.clear();
        return result;
    } catch (const std::exception&) {
        error = "Could not load the brush tip image.";
        return {};
    }
}

} // namespace core
