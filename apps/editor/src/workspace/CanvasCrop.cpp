#include "gui/CanvasView.h"
#include <algorithm>
#include <cmath>

namespace gui {

namespace {
struct CropRatio { const char* name; int width, height; };

constexpr CropRatio CropRatios[]{{"Free", 1, 1}, {"1:1", 1, 1}, {"4:3", 4, 3}, {"3:2", 3, 2}, {"16:9", 16, 9}};
}

void CanvasView::BeginCrop() {
    if (!m_Document || m_Cropping) return;
    m_Cropping = true;
    m_ViewBeforeCrop = *m_View;
    m_CropDraft = m_Document->layers.CanvasBounds();
    m_CropRatio = 0;
    Fit();
}

void CanvasView::CancelCrop() {
    if (!m_Cropping) return;
    m_Cropping = false;
    m_CropAnchor.reset();
    *m_View = m_ViewBeforeCrop;
}

void CanvasView::CropControls() {
    auto& d = m_CropDraft;
    const auto source = m_Document->layers.SourceBounds();
    ImGui::TextWrapped("Canvas crop preview. Drag on the canvas or enter dimensions.");
    constexpr float RatioWidth = 95, PairWidth = 170;
    const auto& style = ImGui::GetStyle();
    const float available = ImGui::GetContentRegionAvail().x;
    const float rowWidth = RatioWidth + 2 * PairWidth + 2 * style.ItemSpacing.x + 3 * style.ItemInnerSpacing.x +
        ImGui::CalcTextSize("Ratio").x + ImGui::CalcTextSize("Origin").x + ImGui::CalcTextSize("Size").x;
    const bool singleRow = available >= rowWidth;
    ImGui::SetNextItemWidth(RatioWidth);
    if (ImGui::BeginCombo("Ratio", CropRatios[m_CropRatio].name)) {
        for (int i = 0; i < IM_ARRAYSIZE(CropRatios); ++i)
            if (ImGui::Selectable(CropRatios[i].name, i == m_CropRatio)) m_CropRatio = i;
        ImGui::EndCombo();
    }
    if (singleRow) ImGui::SameLine();
    ImGui::SetNextItemWidth(PairWidth);
    int origin[2]{d.x, d.y};
    ImGui::InputInt2("Origin", origin);
    d.x = std::clamp(origin[0], 0, source.w - 1);
    d.y = std::clamp(origin[1], 0, source.h - 1);
    if (singleRow) ImGui::SameLine();
    ImGui::SetNextItemWidth(PairWidth);
    int size[2]{d.w, d.h};
    ImGui::InputInt2("Size", size);
    const int maxW = source.w - d.x, maxH = source.h - d.y;
    if (m_CropRatio) {
        const auto [ratio, num, den] = CropRatios[m_CropRatio];
        const int minX = std::max(0, d.x - (num - maxW)), minY = std::max(0, d.y - (den - maxH));
        if (maxW < num && source.w >= num) d.x = minX;
        if (maxH < den && source.h >= den) d.y = minY;
        const int limit = std::min((source.w - d.x) / num, (source.h - d.y) / den);
        if (!limit) {
            m_CropRatio = 0;
            d.w = std::clamp(size[0], 1, maxW);
            d.h = std::clamp(size[1], 1, maxH);
        } else {
            const int requested = size[0] == d.w && size[1] != d.h ? size[1] / den : size[0] / num;
            const int units = std::clamp(requested, 1, limit);
            d.w = units * num;
            d.h = units * den;
        }
    } else {
        d.w = std::clamp(size[0], 1, maxW);
        d.h = std::clamp(size[1], 1, maxH);
    }
    const bool editing = ImGui::IsAnyItemActive();
    if (ImGui::Button("Apply crop") || (!editing && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
        if (core::commands::SetCanvasCrop(*m_Document, d)) {
            CancelCrop();
            Fit();
        }
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel crop") || ImGui::IsKeyPressed(ImGuiKey_Escape)) CancelCrop();
}

void CanvasView::HandleCropInput(bool hovered) {
    const auto& io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    if (io.AppFocusLost || !ImGui::IsMousePosValid(&mouse)) {
        m_CropAnchor.reset();
        return;
    }
    const auto origin = ImageOrigin();
    const auto zoom = m_View->zoom;
    const auto source = m_Document->layers.SourceBounds();
    const auto x = (mouse.x - origin.x) / zoom, y = (mouse.y - origin.y) / zoom;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        x >= 0 && x < source.w && y >= 0 && y < source.h)
        m_CropAnchor = std::array{static_cast<int>(x), static_cast<int>(y)};
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_CropAnchor.reset();
    if (!m_CropAnchor || !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) return;

    const auto [ax, ay] = *m_CropAnchor;
    const int bx = static_cast<int>(std::clamp(x, 0.0f, float(source.w - 1)));
    const int by = static_cast<int>(std::clamp(y, 0.0f, float(source.h - 1)));
    if (!m_CropRatio) {
        m_CropDraft = {std::min(ax, bx), std::min(ay, by), std::abs(bx - ax) + 1, std::abs(by - ay) + 1};
        return;
    }
    const auto [ratio, num, den] = CropRatios[m_CropRatio];
    const auto left = bx < ax, up = by < ay;
    const int limit = std::min((left ? ax + 1 : source.w - ax) / num,
        (up ? ay + 1 : source.h - ay) / den);
    if (!limit) return;
    const int units = std::clamp(std::max((std::abs(bx - ax) + 1) / num,
        (std::abs(by - ay) + 1) / den), 1, limit);
    const int w = units * num, h = units * den;
    m_CropDraft = {left ? ax - w + 1 : ax, up ? ay - h + 1 : ay, w, h};
}

void CanvasView::DrawCropPreview(ImDrawList* draw, ImVec2 top, ImVec2 bottom) const {
    const auto zoom = m_View->zoom;
    const auto d = m_CropDraft;
    const ImVec2 a{top.x + d.x * zoom, top.y + d.y * zoom};
    const ImVec2 b{a.x + d.w * zoom, a.y + d.h * zoom};
    constexpr auto Shade = IM_COL32(0, 0, 0, 150);
    draw->AddRectFilled(top, {bottom.x, a.y}, Shade);
    draw->AddRectFilled({top.x, b.y}, bottom, Shade);
    draw->AddRectFilled({top.x, a.y}, {a.x, b.y}, Shade);
    draw->AddRectFilled({b.x, a.y}, {bottom.x, b.y}, Shade);
    draw->AddRect(a, b, IM_COL32_WHITE);
}

} // namespace gui
