#include "gui/NavigatorPanel.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool Close(float a, float b) { return std::abs(a-b) < 0.001f; }
}

int main() {
    try {
        using namespace gui::navigator;
        Check(!Fit({0,0,0,30}, {20,30}, {320,170}).Valid(), "empty document must be rejected");
        Check(!Fit({10,20,200,100}, {20,30}, {0,170}).Valid(), "empty preview must be rejected");
        const auto map = Fit({100,50,200,100}, {14,26}, {270,110});
        Check(map.Valid(), "nonempty layout");
        Check(Close(map.min.x,39) && Close(map.min.y,26) && Close(map.max.x,259) && Close(map.max.y,136), "aspect-fit center");
        const auto a = map.PreviewPoint({200,100});
        const auto b = map.DocumentPoint(a);
        Check(Close(b.x,200) && Close(b.y,100), "nonzero crop origin round trip");
        const auto c = map.DocumentPoint({999,-10});
        Check(Close(c.x,300) && Close(c.y,50), "drag clamps to image bounds");
        const auto uv = CropUvs({100,50,200,100}, {0,0,400,250});
        Check(Close(uv[0].x,.25f) && Close(uv[0].y,.20f) && Close(uv[1].x,.75f) && Close(uv[1].y,.60f),
            "map in visible crop while sampling the source raster");
        const auto footprint = ClipFootprint({{{50,100},{200,20},{340,100},{180,200}}}, {100,50,200,100});
        Check(footprint.count == 8, "rotated footprint intersects all four crop edges");
        for (int i=0; i<footprint.count; ++i) {
            const auto p = footprint.points[i];
            Check(p.x>=100 && p.x<=300 && p.y>=50 && p.y<=150, "footprint clips to the visible map");
        }
        const auto reflected = ClipFootprint({{{180,200},{340,100},{200,20},{50,100}}}, {100,50,200,100});
        Check(reflected.count == footprint.count, "mirrored winding preserves navigator shape");
        const auto all = ClipFootprint({{{50,20},{340,20},{340,200},{50,200}}}, {100,50,200,100});
        Check(all.count == 4, "a fully zoomed-out viewport outlines the entire document");
        const auto off = ClipFootprint({{{-50,-50},{-5,-50},{-5,-5},{-50,-5}}}, {100,50,200,100});
        Check(off.count == 0, "off-document viewport has no visible polygon");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
