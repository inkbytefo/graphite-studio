#pragma once

#include "core/LayerStack.h"
#include <array>

namespace gui {

struct DocumentPreset {
    const char* label;
    int width, height, ppi;
};

inline constexpr int CustomPreset = 0, DefaultPreset = 1, A4Preset = 3, SquarePreset = 5;
inline constexpr std::array DocumentPresets{
    DocumentPreset{"Custom", 0, 0, core::LayerStack::DefaultPpi},
    DocumentPreset{"Full HD", 1920, 1080, core::LayerStack::DefaultPpi},
    DocumentPreset{"4K UHD", 3840, 2160, core::LayerStack::DefaultPpi},
    DocumentPreset{"A4 print", 2480, 3508, 300},
    DocumentPreset{"A3 print", 3508, 4960, 300},
    DocumentPreset{"Square", 1080, 1080, core::LayerStack::DefaultPpi},
};

int RenderDocumentPresets(int selected, int customWidth, int customHeight);

} // namespace gui
