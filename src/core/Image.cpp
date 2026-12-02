#include "core/Image.h"
#include "platform/FileDialogs.h"
#include "core/Document.h"
#include <cctype>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <iostream>
#include <algorithm>

#define STB_IMAGE_IMPLEMENTATION
#include "thirdparty/stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "thirdparty/stb/stb_image_write.h"

namespace core {

Image::Image()
    : m_Width(0), m_Height(0), m_Channels(0) {}

Image::Image(int width, int height, int channels) {
    CreateEmpty(width, height, channels);
}

Image::Image(int width, int height, std::vector<unsigned char> rgba)
    : m_Width(width), m_Height(height), m_Channels(4), m_Pixels(std::move(rgba)) {
    if (!Document::ValidDimensions(width, height) || m_Pixels.size() != std::size_t(width) * height * 4)
        throw std::invalid_argument("Invalid export image.");
}

Image::~Image() {
    Clear();
}

bool Image::LoadFromFile(const std::string& filepath) {
    Clear();

    int width, height, channels;
#ifdef _WIN32
    FILE* handle = _wfopen(platform::UTF8ToWString(filepath).c_str(), L"rb");
#else
    FILE* handle = fopen(filepath.c_str(), "rb");
#endif
    const auto close = [](FILE* input) { fclose(input); };
    std::unique_ptr<FILE, decltype(close)> file(handle, close);
    if (!file || !stbi_info_from_file(file.get(), &width, &height, &channels) ||
        !Document::ValidDimensions(width, height)) return false;

    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> data(
        stbi_load_from_file(file.get(), &width, &height, &channels, 4), stbi_image_free);
    if (!data || !Document::ValidDimensions(width, height)) return false;
    m_Width = width;
    m_Height = height;
    m_Channels = 4;
    m_Pixels.assign(data.get(), data.get() + std::size_t(width) * height * 4);
    return true;
}

bool Image::LoadFromMemory(const std::vector<unsigned char>& bytes, int maxSide) {
    if (bytes.empty() || bytes.size() > 16 * 1024 * 1024) return false;
    int width, height, channels;
    const int size = static_cast<int>(bytes.size());
    if (!stbi_info_from_memory(bytes.data(), size, &width, &height, &channels) ||
        !Document::ValidDimensions(width, height) || (maxSide > 0 && (width > maxSide || height > maxSide))) return false;
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), size, &width, &height, &channels, 4), stbi_image_free);
    if (!pixels || !Document::ValidDimensions(width, height)) return false;
    m_Pixels.assign(pixels.get(), pixels.get() + std::size_t(width) * height * 4);
    m_Width = width;
    m_Height = height;
    m_Channels = 4;
    return true;
}

std::vector<unsigned char> Image::EncodePng() const {
    if (!IsLoaded()) return {};
    int size = 0;
    const auto release = [](unsigned char* data) { STBIW_FREE(data); };
    std::unique_ptr<unsigned char, decltype(release)> bytes(
        stbi_write_png_to_mem(m_Pixels.data(), m_Width * m_Channels, m_Width, m_Height, m_Channels, &size),
        release);
    return bytes && size > 0 ? std::vector<unsigned char>(bytes.get(), bytes.get() + size) : std::vector<unsigned char>{};
}

struct ImageOutput {
    FILE* file;
    bool ok = true;
};

static void stbi_write_func_file(void* context, void* data, int size) {
    auto& output = *static_cast<ImageOutput*>(context);
    if (size > 0) output.ok = fwrite(data, 1, size, output.file) == static_cast<std::size_t>(size) && output.ok;
}

namespace {
void WriteBigEndian(unsigned char* target, std::uint32_t value) {
    for (int i = 3; i >= 0; --i) {
        target[i] = static_cast<unsigned char>(value);
        value >>= 8;
    }
}

bool WritePrintPng(ImageOutput& out, const std::vector<unsigned char>& png, int ppi) {
    constexpr int AfterHeader = 33;
    if (png.size() < AfterHeader) return false;
    unsigned char chunk[21]{0, 0, 0, 9, 'p', 'H', 'Y', 's'};
    const auto pixelsPerMeter = static_cast<std::uint32_t>(std::lround(ppi / 0.0254));
    WriteBigEndian(chunk + 8, pixelsPerMeter);
    WriteBigEndian(chunk + 12, pixelsPerMeter);
    chunk[16] = 1;
    WriteBigEndian(chunk + 17, stbiw__crc32(chunk + 4, 13));
    out.ok = fwrite(png.data(), 1, AfterHeader, out.file) == AfterHeader &&
        fwrite(chunk, 1, sizeof(chunk), out.file) == sizeof(chunk) &&
        fwrite(png.data() + AfterHeader, 1, png.size() - AfterHeader, out.file) == png.size() - AfterHeader;
    return out.ok;
}
}

bool Image::SaveToFile(const std::string& filepath, int resolutionPpi) const {
    if (!IsLoaded()) {
        std::cerr << "Cannot save empty image!" << std::endl;
        return false;
    }

    size_t dotPos = filepath.find_last_of('.');
    if (dotPos == std::string::npos) {
        std::cerr << "Invalid output file path (no extension)!" << std::endl;
        return false;
    }

    std::string ext = filepath.substr(dotPos + 1);
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext != "png" && ext != "jpg" && ext != "jpeg" && ext != "bmp" && ext != "tga") return false;

    FILE* f = nullptr;
#ifdef _WIN32
    std::wstring wpath = platform::UTF8ToWString(filepath);
    f = _wfopen(wpath.c_str(), L"wb");
#else
    f = fopen(filepath.c_str(), "wb");
#endif

    if (!f) {
        std::cerr << "Failed to open output file: " << filepath << std::endl;
        return false;
    }

    ImageOutput output{f};
    int result = 0;
    if (ext == "png" && resolutionPpi > 0) {
        result = WritePrintPng(output, EncodePng(), resolutionPpi);
    } else if (ext == "png") {
        result = stbi_write_png_to_func(stbi_write_func_file, &output, m_Width, m_Height, m_Channels, m_Pixels.data(), m_Width * m_Channels);
    } else if (ext == "jpg" || ext == "jpeg") {
        result = stbi_write_jpg_to_func(stbi_write_func_file, &output, m_Width, m_Height, m_Channels, m_Pixels.data(), 90);
    } else if (ext == "bmp") {
        result = stbi_write_bmp_to_func(stbi_write_func_file, &output, m_Width, m_Height, m_Channels, m_Pixels.data());
    } else if (ext == "tga") {
        result = stbi_write_tga_to_func(stbi_write_func_file, &output, m_Width, m_Height, m_Channels, m_Pixels.data());
    }

    const bool closed = fclose(f) == 0;
    return result != 0 && output.ok && closed;
}

void Image::CreateEmpty(int width, int height, int channels, unsigned char fillValue) {
    Clear();
    m_Width = width;
    m_Height = height;
    m_Channels = channels;
    m_Pixels.resize(m_Width * m_Height * m_Channels, fillValue);
}

void Image::Clear() {
    m_Width = 0;
    m_Height = 0;
    m_Channels = 0;
    m_Pixels.clear();
}

} // namespace core
