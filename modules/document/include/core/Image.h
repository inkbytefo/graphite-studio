#pragma once

#include <string>
#include <vector>
#include <utility>

namespace core {

class Image {
public:
    Image();
    Image(int width, int height, int channels = 4);
    Image(int width, int height, std::vector<unsigned char> rgba);
    ~Image();

    // Load from disk (PNG, JPG, TGA, BMP, PSD)
    bool LoadFromMemory(const std::vector<unsigned char>& bytes, int maxSide = 0);
    bool LoadFromFile(const std::string& filepath);
    
    // Save to disk (detects format from extension: png, jpg, bmp, tga)
    std::vector<unsigned char> EncodePng() const;
    bool SaveToFile(const std::string& filepath, int resolutionPpi = 0) const;

    // Create a blank image
    void CreateEmpty(int width, int height, int channels = 4, unsigned char fillValue = 255);

    // Getters
    int GetWidth() const { return m_Width; }
    int GetHeight() const { return m_Height; }
    int GetChannels() const { return m_Channels; }
    const unsigned char* GetPixels() const { return m_Pixels.data(); }
    unsigned char* GetPixels() { return m_Pixels.data(); }

    std::vector<unsigned char> TakePixels() { return std::move(m_Pixels); }

    bool IsLoaded() const { return !m_Pixels.empty(); }

    // Clear memory
    void Clear();

private:
    int m_Width;
    int m_Height;
    int m_Channels;
    std::vector<unsigned char> m_Pixels;
};

} // namespace core
