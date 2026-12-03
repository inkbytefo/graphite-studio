#pragma once

#include "core/Layer.h"
#include "imgui.h"
#include <functional>
#include <optional>

namespace gui {

struct BlueprintGuideState {
    bool visible = true;
    // Store source pixels so hiding/cropping an area never moves existing guides.
    std::optional<int> vertical, horizontal;
};

int BlueprintMajorTick(float zoom);
inline float BlueprintTickPixel(float worldOrigin, int boundsOrigin, int offset, float zoom) {
    return worldOrigin + (boundsOrigin + offset) * zoom;
}

ImVec2 BlueprintRulerGutters();
void RenderBlueprintControls(BlueprintGuideState& state, const core::Rect& bounds);
void DrawBlueprintRulers(ImDrawList& draw, ImVec2 railTop, ImVec2 imageViewportTop, ImVec2 railBottom,
                         ImVec2 sourceOrigin, float zoom, const core::Rect& display);
void DrawBlueprintGuides(ImDrawList& draw, const BlueprintGuideState& state, ImVec2 sourceOrigin,
                         float zoom, const core::Rect& display);

void DrawBlueprintGuidesProjected(ImDrawList& draw, const BlueprintGuideState& state, const core::Rect& display,
                                   const std::function<ImVec2(ImVec2)>& toScreen);

} // namespace gui
