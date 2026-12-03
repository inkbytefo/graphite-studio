#include "core/VectorSvg.h"
#include <iostream>
using namespace core;
int main() {
    const auto svg = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="96" viewBox="0 0 120 96"><g transform="translate(2 3)"><path d="M 10 20 c 0 -4 5 -7 10 -7 L 50 20 42 60 Z M 25 25 H 35 V 35 H 25 Z" fill="#285480" fill-rule="evenodd" stroke="#f8c97e" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></g></svg>)svg";
    SvgVectors read, again;
    std::string error;
    if (!ParseVectorSvg(svg, read, error) || read.width != 120 || read.height != 96 ||
        read.artwork.size() != 1 || read.artwork[0].contours.size() != 2 ||
        read.artwork[0].contours[0].nodes.front().point != VectorPoint{12,23}) { std::cerr << error; return 1; }
    if (!ParseVectorSvg(EncodeVectorSvg(read.artwork, {0, 0, read.width, read.height}), again, error) ||
        again.artwork != read.artwork) { std::cerr << error; return 2; }
    for (const auto* bad : {"<!DOCTYPE svg><svg/>", "<svg><image href='bad'/></svg>", "<svg><path d='M 2 3 L NaN 2'/></svg>",
        "<svg><g opacity='0.5'><rect width='5' height='7'/></g></svg>", "<svg><path d='M0 1 L 4 5'></svg>"})
        if (ParseVectorSvg(bad, again, error)) return 3;
    std::cout << "Compound SVG paths and strict interchange verified.\n";
}
