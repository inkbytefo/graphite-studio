#include "gui/CanvasProjection.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
bool Close(float a, float b) { return std::abs(a - b) < .003f; }
void Check(bool pass, const char* note) {
    if (!pass) throw std::runtime_error(note);
}
void Point(ImVec2 p, ImVec2 expected, const char* note) {
    Check(Close(p.x, expected.x) && Close(p.y, expected.y), note);
}
}

int main() {
    try {
        using namespace gui;
        const CanvasOrientation upright;
        const CanvasOrientation mirrored{0, true};
        const CanvasOrientation clockwise{90, false};
        const CanvasOrientation both{90, true};
        Point(upright.Apply({4, 9}), {4, 9}, "upright");
        Point(mirrored.Apply({4, 9}), {-4, 9}, "horizontal mirror");
        Point(clockwise.Apply({4, 9}), {-9, 4}, "clockwise rotation in screen coordinates");
        Point(both.Apply({4, 9}), {-9, -4}, "mirror in source axes then rotate");
        Point(clockwise.Extent(500, 300), {300, 500}, "quarter-turn fitting extent");
        Point(CanvasOrientation{45, false}.Extent(100, 100), {std::sqrt(20000.f), std::sqrt(20000.f)}, "diagonal extent");
        Check(CanvasOrientation{360, false}.IsIdentity(), "full turn normalizes");
        Check(CanvasOrientation{-450, true}.Degrees() == -90, "multi-turn rotation normalizes");
        Check(CanvasOrientation{NAN, false}.IsIdentity(), "non-finite angle rejected");
        const ImVec2 source{227.5f, 184.1f}, center{370, 260}, viewport{841, 519};
        for (float angle : {-180.f, -117.f, -15.f, 0.f, 35.f, 90.f, 179.9f}) {
            for (bool mirror : {false, true}) {
                CanvasOrientation basis{angle, mirror};
                CanvasProjection p{basis, center, viewport, .8f};
                const auto screen = p.ToScreen(source);
                Point(p.ToDocument(screen), source, "round trip with a nonzero crop center");
                Point(p.ToScreen(center), viewport, "source center projects to viewport anchor");
                auto zoomed = p;
                const ImVec2 newPan = PanForZoom({-31, 18}, .8f, 3.f, {90, -30});
                Point(newPan, {-363.75f, 150.f}, "zoom preserves pointer anchor");
                zoomed.zoom = 3.f;
                zoomed.screenCenter = {viewport.x + newPan.x + 31, viewport.y + newPan.y - 18};
                const ImVec2 anchor{viewport.x + 121, viewport.y - 48};
                Point(p.ToDocument(anchor), zoomed.ToDocument(anchor), "zoom invariance through orientation");
                const auto oldBasis = CanvasOrientation{21.f, false};
                const auto contentVector = oldBasis.Inverse({-53, 121});
                const auto rotatedPan = basis.Apply(contentVector);
                Point(basis.Inverse(rotatedPan), contentVector, "panned anchor survives orientation change");
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
