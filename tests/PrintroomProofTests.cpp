#include "gui/PrintroomProofMath.h"
#include <cmath>
#include <cstdlib>

using namespace gui::proof;
void check(bool ok) { if (!ok) std::abort(); }
int main() {
    check(PaperTone(0, 0, 0, 255) == 0);
    check(PaperTone(0, 0, 0, 0) == 255);
    check(PaperTone(0, 0, 0, 128) == 127);
    check(PaperTone(0, 255, 0, 255) > PaperTone(255, 0, 0, 255));
    check(InkTone(127, 128) == 0 && InkTone(128, 128) == 255);
    const auto portrait = FitA4(100, 200, false, 10);
    check(portrait.width == 210 && portrait.height == 297);
    check(std::abs(portrait.art.w - 138.5f) < .01f && portrait.art.h == 277);
    check(std::abs(portrait.art.x - (210 - 138.5f)/2) < .01f && portrait.art.y == 10);
    const auto landscape = FitA4(1000, 500, true, 10);
    check(landscape.art.w == 277 && std::abs(landscape.art.h - 138.5f) < .01f);
    check(FitA4(0, 1024, false, 0).art.w == 0);
    check(FitA4(1, 1, false, 500).art.w > 0); // clamp impossible margins
}
