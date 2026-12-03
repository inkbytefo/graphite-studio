#pragma once

#include <algorithm>

namespace gui::proof {

// Composite straight RGBA onto opaque white before thresholding. These are
// display-referred RGB weights, not an ICC profile or a printer simulation.
constexpr unsigned char PaperTone(unsigned char r, unsigned char g, unsigned char b, unsigned char opacity) {
    const unsigned int luma = (54U * r + 183U * g + 19U * b + 128U) / 256U;
    return static_cast<unsigned char>((luma * opacity + 255U * (255U - opacity) + 127U) / 255U);
}

constexpr unsigned char InkTone(unsigned char tone, unsigned int threshold) {
    return tone < threshold ? 0 : 255;
}

struct ProofRect { float x = 0, y = 0, w = 0, h = 0; };
struct A4Proof { float width, height; ProofRect art; };

constexpr A4Proof FitA4(int artWidth, int artHeight, bool landscape, float marginMm) {
    A4Proof page{landscape ? 297.f : 210.f, landscape ? 210.f : 297.f, {}};
    if (artWidth <= 0 || artHeight <= 0) return page;
    const float margin = std::clamp(marginMm, 0.f, 100.f);
    const float scale = std::min((page.width - 2 * margin) / artWidth, (page.height - 2 * margin) / artHeight);
    const auto w = artWidth * scale, h = artHeight * scale;
    page.art = {(page.width - w) / 2.f, (page.height - h) / 2.f, w, h};
    return page;
}

} // namespace gui::proof
