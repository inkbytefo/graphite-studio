#include "core/BrushTipTexture.h"
#include "core/Image.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace core;

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct TestDirectory {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("graphite-brush-tip-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    TestDirectory() { Check(std::filesystem::create_directory(path), "create temporary directory"); }
    ~TestDirectory() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};

void Save(const std::filesystem::path& path, int width, int height, std::vector<unsigned char> rgba) {
    const auto png = Image(width, height, std::move(rgba)).EncodePng();
    std::ofstream out(path, std::ios::binary);
    Check(!png.empty() && bool(out.write(reinterpret_cast<const char*>(png.data()), png.size())), "write PNG fixture");
}

void CustomTip(const TestDirectory& temp) {
    const auto path = temp.path / "gray-alpha.png";
    Save(path, 2, 2, {0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 128, 0, 0, 0, 0});
    std::string error = "previous";
    const auto tip = LoadBrushTipTexture(path, error);
    Check(tip && error.empty() && tip->Width() == 2 && tip->Height() == 2, "load dimensions");
    Check(tip->Coverage(-1, -1) == 1.f && tip->Coverage(1, -1) == 0.f, "black full, white empty");
    Check(std::abs(tip->Coverage(-1, 1) - 128.f / 255) < .001f && tip->Coverage(1, 1) == 0.f, "source alpha reduces ink");
    Check(std::abs(tip->Coverage(0, 0) - (1.f + 128.f / 255) * .25f) < .001f, "bilinear interpolation");
    Check(tip->Coverage(1.01f, 0) == 0 && tip->Coverage(0, std::numeric_limits<float>::infinity()) == 0,
          "outside and invalid coordinates are empty");
}

void RejectBadFiles(const TestDirectory& temp) {
    std::string error;
    Check(!LoadBrushTipTexture(temp.path / "missing.png", error) && !error.empty(), "missing file rejected");
    const auto bad = temp.path / "invalid.png";
    { std::ofstream out(bad); out << "not a PNG"; }
    Check(!LoadBrushTipTexture(bad, error) && !error.empty(), "invalid format rejected");
    const auto tooManyBytes = temp.path / "large.png";
    { std::ofstream out(tooManyBytes, std::ios::binary); out.seekp(9 * 1024 * 1024); out.put('x'); }
    Check(!LoadBrushTipTexture(tooManyBytes, error) && !error.empty(), "encoded limit");
    const auto tooWide = temp.path / "wide.png";
    Save(tooWide, 1025, 2, std::vector<unsigned char>(1025 * 2 * 4));
    Check(!LoadBrushTipTexture(tooWide, error) && !error.empty(), "dimension limit");
}

void BuiltIns() {
    const auto grain = BuiltInBrushTipTexture(BrushTexturePreset::Grain);
    const auto dry = BuiltInBrushTipTexture(BrushTexturePreset::Dry);
    Check(grain && dry && grain != dry, "both presets exist");
    Check(grain == BuiltInBrushTipTexture(BrushTexturePreset::Grain), "preset is deterministic and reusable");
    Check(grain->Coverage(1, 1) == 0 && dry->Coverage(1, 1) == 0, "preset tips have empty corners");
    float averages[2]{};
    bool varied[2]{};
    const auto pens = {grain, dry};
    int i = 0;
    for (const auto& tip : pens) {
        float previous = -1;
        for (int y = -8; y <= 8; ++y) {
            for (int x = -8; x <= 8; ++x) {
                const float value = tip->Coverage(x * .05f, y * .05f);
                if (previous >= 0 && std::abs(previous - value) > .05f) varied[i] = true;
                averages[i] += value;
                previous = value;
            }
        }
        ++i;
    }
    Check(varied[0] && varied[1] && averages[0] > 50.f && averages[1] > 20.f &&
          std::abs(averages[0] - averages[1]) > 10.f, "presets have visible, distinct grain");
    Check(!BuiltInBrushTipTexture(static_cast<BrushTexturePreset>(99)), "unknown preset rejected");
}
} // namespace

int main() {
    try {
        const TestDirectory temp;
        CustomTip(temp);
        RejectBadFiles(temp);
        BuiltIns();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
