#pragma once
#include "core/Layer.h"
#include <filesystem>
#include <string_view>

namespace core {

inline constexpr std::size_t MaxSvgBytes = 512 * 1024;
class LayerStack;

struct SvgVectors {
    int width = 0, height = 0;
    VectorArtwork artwork;
};

bool ParseVectorSvg(std::string_view text, SvgVectors& result, std::string& error);
std::string EncodeVectorSvg(const VectorArtwork& artwork, Rect view);
bool ReadVectorSvg(const std::filesystem::path& path, SvgVectors& result, std::string& error);
bool CanExportSelectedVectors(const LayerStack& layers);
bool ExportSelectedVectors(const LayerStack& layers, const std::filesystem::path& path,
                            std::string& error, bool replace);
bool SaveVectorSvg(const std::filesystem::path& path, const VectorArtwork& artwork,
                   Rect view, std::string& error, bool replace);
}
