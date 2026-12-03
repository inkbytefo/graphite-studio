#include "gui/BlueprintGuides.h"

int main() {
    using gui::BlueprintMajorTick;
    using gui::BlueprintTickPixel;
    if (BlueprintMajorTick(0.02f) != 5000 || BlueprintMajorTick(0.5f) != 200 ||
        BlueprintMajorTick(1.0f) != 100 || BlueprintMajorTick(2.0f) != 50 ||
        BlueprintMajorTick(64.0f) != 2 || BlueprintMajorTick(0.0f) != 1)
        return 1;
    if (BlueprintTickPixel(19, 40, 7, 2.0f) != 113.0f ||
        BlueprintTickPixel(19, 40, 0, 0.5f) != 39.0f ||
        BlueprintTickPixel(-40, 15, 4, 2.0f) != -2.0f)
        return 2;
}
