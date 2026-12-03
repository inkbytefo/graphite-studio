#include "gui/BlueprintGuides.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gui {

int BlueprintMajorTick(float zoom) {
    if (!std::isfinite(zoom) || zoom <= 0.0f) return 1;
    const auto ideal = 84.0f / zoom;
    for (int decade = 1; decade <= 10000000; decade *= 10)
        for (int factor : {1, 2, 5}) {
            const int step = decade * factor;
            if (step >= ideal) return step;
        }
    return 100000000;
}

ImVec2 BlueprintRulerGutters() {
    const float font = ImGui::GetFontSize();
    return {font * 3.35f, font * 1.6f};
}

void RenderBlueprintControls(BlueprintGuideState& state, const core::Rect& bounds) {
    const auto before = ImGui::GetCursorPosX();
    ImGui::SetCursorPosX(before + ImGui::GetStyle().ItemSpacing.x);
    ImGui::Checkbox("Guides", &state.visible);
    if (!state.visible) return;

    const float width = ImGui::GetFontSize() * 4.2f;
    auto field = [&](const char* id, std::optional<int>& value, int start, int extent) {
        int local = value ? *value - start : extent / 2;
        ImGui::SetNextItemWidth(width);
        if (ImGui::InputInt(id, &local, 0, 0)) value = start + std::clamp(local, 0, extent);
    };
    if (ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 20.0f) ImGui::SameLine();
    field("Guide X", state.vertical, bounds.x, bounds.w);
    ImGui::SameLine();
    field("Guide Y", state.horizontal, bounds.y, bounds.h);
    ImGui::SameLine();
    if (ImGui::SmallButton("Center")) {
        state.vertical.reset();
        state.horizontal.reset();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Center both view guides. Coordinates are relative to the visible canvas.");
}

void DrawBlueprintRulers(ImDrawList& draw, ImVec2 railTop, ImVec2 viewportTop, ImVec2 railBottom,
                         ImVec2 sourceOrigin, float zoom, const core::Rect& display) {
    if (display.Empty() || !std::isfinite(zoom) || zoom <= 0.0f) return;
    const auto border = ImGui::GetColorU32(ImGuiCol_Border);
    const auto accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
    const auto text = ImGui::GetColorU32(ImGuiCol_Text);
    const auto rail = ImGui::GetColorU32(ImGuiCol_MenuBarBg);
    draw.AddRectFilled(railTop, {railBottom.x, viewportTop.y}, rail);
    draw.AddRectFilled({railTop.x, viewportTop.y}, {viewportTop.x, railBottom.y}, rail);
    draw.AddLine({railTop.x, viewportTop.y}, {railBottom.x, viewportTop.y}, border);
    draw.AddLine({viewportTop.x, railTop.y}, {viewportTop.x, railBottom.y}, border);
    const float h = ImGui::GetFontSize();
    draw.AddText({railTop.x + h * .43f, railTop.y + (viewportTop.y - railTop.y - h) * .5f}, accent, "px");
    const int major = BlueprintMajorTick(zoom);
    const int minor = std::max(1, major / 5);
    auto ruler = [&](bool horizontal, float worldOrigin, int start, int extent, const ImVec2& begin, const ImVec2& end) {
        draw.PushClipRect(begin, end, true);
        const float screenMin = horizontal ? begin.x : begin.y;
        const float screenMax = horizontal ? end.x : end.y;
        const float base = BlueprintTickPixel(worldOrigin, start, 0, zoom);
        // Only loop over ticks visible in the viewport, not the full canvas.
        const float first = (screenMin - base) / zoom;
        const float last = (screenMax - base) / zoom;
        if (last >= 0.0f && first <= extent) {
            const int step = zoom * minor >= 3.5f ? minor : major;
            const int lo = static_cast<int>(std::ceil(std::max(0.0f, first) / step)) * step;
            const int hi = static_cast<int>(std::min(static_cast<float>(extent), last));
            for (int v = lo; v <= hi; v += step) {
                const float screen = base + v * zoom;
                const bool labeled = v % major == 0;
                const float mark = h * (labeled ? .54f : .24f);
                if (horizontal)
                    draw.AddLine({screen, end.y - mark}, {screen, end.y}, accent);
                else
                    draw.AddLine({end.x - mark, screen}, {end.x, screen}, accent);
                if (!labeled) continue;
                char label[18]{};
                std::snprintf(label, sizeof(label), "%d", v);
                const float width = ImGui::CalcTextSize(label).x;
                if (horizontal && screen + width + 3.0f < end.x)
                    draw.AddText({screen + 3.0f, begin.y + 1.0f}, text, label);
                else if (!horizontal && screen + h * .5f < end.y && screen - h * .5f >= begin.y)
                    draw.AddText({end.x - width - h * .63f, screen - h * .5f}, text, label);
            }
        }
        draw.PopClipRect();
    };
    ruler(true, sourceOrigin.x, display.x, display.w, {viewportTop.x, railTop.y}, {railBottom.x, viewportTop.y});
    ruler(false, sourceOrigin.y, display.y, display.h, {railTop.x, viewportTop.y}, {viewportTop.x, railBottom.y});
}

void DrawBlueprintGuidesProjected(ImDrawList& draw, const BlueprintGuideState& state, const core::Rect& display,
                                   const std::function<ImVec2(ImVec2)>& toScreen) {
    if (!state.visible || display.Empty()) return;
    const int x = state.vertical.value_or(display.x + display.w / 2);
    const int y = state.horizontal.value_or(display.y + display.h / 2);
    const auto line = ImGui::GetColorU32(ImGuiCol_CheckMark, .85f);
    const auto shadow = IM_COL32(15, 25, 38, 180);
    const auto guide = [&](ImVec2 first, ImVec2 last) {
        const auto a = toScreen(first), b = toScreen(last);
        draw.AddLine(a, b, shadow, 3.0f);
        draw.AddLine(a, b, line);
    };
    if (x >= display.x && x <= display.x + display.w)
        guide({float(x), float(display.y)}, {float(x), float(display.y + display.h)});
    if (y >= display.y && y <= display.y + display.h)
        guide({float(display.x), float(y)}, {float(display.x + display.w), float(y)});
}

void DrawBlueprintGuides(ImDrawList& draw, const BlueprintGuideState& state, ImVec2 sourceOrigin,
                         float zoom, const core::Rect& display) {
    if (!state.visible || display.Empty()) return;
    const ImVec2 lo{BlueprintTickPixel(sourceOrigin.x, display.x, 0, zoom),
                    BlueprintTickPixel(sourceOrigin.y, display.y, 0, zoom)};
    const ImVec2 hi{lo.x + display.w * zoom, lo.y + display.h * zoom};
    const int x = state.vertical.value_or(display.x + display.w / 2);
    const int y = state.horizontal.value_or(display.y + display.h / 2);
    const auto line = ImGui::GetColorU32(ImGuiCol_CheckMark, .85f);
    const auto shadow = IM_COL32(15, 25, 38, 180);
    draw.PushClipRect(lo, hi, true);
    if (x >= display.x && x <= display.x + display.w) {
        const float p = BlueprintTickPixel(sourceOrigin.x, x, 0, zoom);
        draw.AddLine({p, lo.y}, {p, hi.y}, shadow, 3.0f);
        draw.AddLine({p, lo.y}, {p, hi.y}, line);
    }
    if (y >= display.y && y <= display.y + display.h) {
        const float p = BlueprintTickPixel(sourceOrigin.y, y, 0, zoom);
        draw.AddLine({lo.x, p}, {hi.x, p}, shadow, 3.0f);
        draw.AddLine({lo.x, p}, {hi.x, p}, line);
    }
    draw.PopClipRect();
}

} // namespace gui
