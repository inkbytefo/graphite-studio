#include "render2d/VectorRaster.h"
#include <algorithm>
#include <iostream>
using namespace core;
int main() {
    auto shape = VectorEllipse({4, 7}, {61, 58});
    shape.contours.push_back(VectorEllipse({24, 19}, {44, 42}).contours[0]);
    shape.fill = {30, 90, 180, 180};
    shape.stroke = {246, 186, 97, 255};
    shape.strokeWidth = 2;
    Bytes whole, right;
    if (!render2d::RasterizeVectors({shape}, {0,0,64,64}, whole) ||
        !render2d::RasterizeVectors({shape}, {32,0,32,64}, right)) return 1;
    if (whole[(30*64+36)*4+3] != 0 || whole[(32*64+12)*4+3] != 180) return 2;
    for (int y=0; y<64; ++y)
        if (!std::equal(right.begin()+y*128, right.begin()+(y+1)*128, whole.begin()+y*256+128)) return 3;
    const auto soft = [n=0](unsigned char x) mutable { return (++n)%4==0 && x>0 && x<180; };
    if (!std::any_of(whole.begin(), whole.end(), soft)) return 4;
    std::cout << "Compound hole, antialiasing and tile edges verified.\n";
}
