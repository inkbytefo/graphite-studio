#include "gui/Workspace.h"
#include "gui/Theme.h"
#include "core/DocumentCommands.h"
#include <algorithm>
#include <cmath>

namespace gui {
namespace {
constexpr const char* CurveChannels[] = {"RGB master", "Red", "Green", "Blue"};
constexpr const char* HistogramChannels[] = {"Luminance", "Red", "Green", "Blue"};
// Chart encodings carry data, not chrome state; color is duplicated by the visible channel label.
constexpr ImVec4 ChannelColors[] = {Gold, {0.94f, 0.55f, 0.50f, 1.0f},
    {0.58f, 0.77f, 0.51f, 1.0f}, {0.53f, 0.69f, 0.90f, 1.0f}};
}

void Workspace::RenderCurve(core::Layer& layer) {
    if (ImGui::Combo("Curve channel", &m_CurveChannel, CurveChannels, IM_ARRAYSIZE(CurveChannels))) {
        FinishProperty();
        m_CurvePoint = -1;
    }
    const auto channel = [&](auto& properties) -> decltype(auto) {
        return (m_CurveChannel == 0 ? properties.curve : properties.channelCurves[m_CurveChannel - 1]);
    };
    const auto before = layer.props;
    auto edited = before;
    auto& points = channel(edited);
    const ImVec2 size{std::max(64.0f, ImGui::GetContentRegionAvail().x), 128.0f};
    ImGui::InvisibleButton("##Curve", size, ImGuiButtonFlags_MouseButtonLeft);
    const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    const auto mouse = ImGui::GetIO().MousePos;
    const auto screen = [&](const core::CurvePoint& p) {
        return ImVec2{lo.x + size.x * p[0], hi.y - size.y * p[1]};
    };
    const float x = std::clamp((mouse.x - lo.x) / size.x, 0.0f, 1.0f);
    const float y = std::clamp((hi.y - mouse.y) / size.y, 0.0f, 1.0f);
    int hit = -1;
    float nearest = 9.0f;
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        const auto pos = screen(points[i]);
        const float distance = std::hypot(mouse.x - pos.x, mouse.y - pos.y);
        if (distance < nearest) { nearest = distance; hit = i; }
    }
    if (ImGui::IsItemActivated()) {
        m_CurvePoint = hit;
        if (hit < 0 && points.size() < core::MaxCurvePoints) {
            const auto next = std::upper_bound(points.begin(), points.end(), x,
                [](float value, const auto& p) { return value < p[0]; });
            if (next != points.begin() && next != points.end() && x - (next - 1)->at(0) > 0.002f &&
                next->at(0) - x > 0.002f) {
                m_CurvePoint = static_cast<int>(next - points.begin());
                points.insert(next, {x, y});
            }
        }
    }
    if (ImGui::IsItemActive() && m_CurvePoint >= 0 && m_CurvePoint < static_cast<int>(points.size())) {
        auto& point = points[m_CurvePoint];
        if (m_CurvePoint > 0 && m_CurvePoint + 1 < static_cast<int>(points.size())) {
            const float low = points[m_CurvePoint - 1][0] + 0.0011f;
            const float high = points[m_CurvePoint + 1][0] - 0.0011f;
            if (low <= high) point[0] = std::clamp(x, low, high);
        }
        point[1] = y;
    }
    const bool remove = ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        hit > 0 && hit + 1 < static_cast<int>(points.size());
    if (remove) points.erase(points.begin() + hit);
    const bool changed = points != channel(before);
    TrackProperty(layer, before, "Edit curves", edited, changed);

    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(lo, hi, true);
    draw->AddRectFilled(lo, hi, ImGui::GetColorU32(ImGuiCol_FrameBg));
    const auto grid = ImGui::GetColorU32(ImGuiCol_Border);
    for (int i = 1; i < 4; ++i) {
        const float gx = lo.x + size.x * i / 4, gy = lo.y + size.y * i / 4;
        draw->AddLine({gx, lo.y}, {gx, hi.y}, grid);
        draw->AddLine({lo.x, gy}, {hi.x, gy}, grid);
    }
    draw->AddLine({lo.x, hi.y}, {hi.x, lo.y}, grid);
    const auto color = ImGui::GetColorU32(ChannelColors[m_CurveChannel]);
    for (int i = 1; i < static_cast<int>(points.size()); ++i)
        draw->AddLine(screen(points[i - 1]), screen(points[i]), color, 1.5f);
    for (const auto& point : points) draw->AddCircleFilled(screen(point), 3.5f, color);
    draw->PopClipRect();
    ImGui::SetItemTooltip("Click to add, drag to move, right-click to remove");
    if (ImGui::SmallButton("Reset channel")) {
        FinishProperty();
        auto reset = layer.props;
        channel(reset) = core::IdentityToneCurve;
        core::commands::UpdateLayer(*Active(), layer.id, reset, "Reset curves");
    }
}

void Workspace::RenderHistogram(const core::Document& document) {
    if (!ImGui::CollapsingHeader("Histogram")) return;
    const auto revision = document.layers.Revision();
    if (!m_Canvas.Busy() && !m_Canvas.Transforming() && !m_Property.layer && (m_HistogramTab != m_Current || m_HistogramRevision != revision)) {
        const auto bins = m_Canvas.Composite().HistogramRgb(document.layers);
        const render2d::HistogramBins* channels[] = {&bins.luminance, &bins.red, &bins.green, &bins.blue};
        for (int channel = 0; channel < 4; ++channel)
            std::transform(channels[channel]->begin(), channels[channel]->end(), m_Histogram[channel].begin(),
                [](auto count) { return static_cast<float>(count); });
        m_HistogramTab = m_Current;
        m_HistogramRevision = revision;
    }
    ImGui::Combo("Histogram channel", &m_HistogramChannel, HistogramChannels, IM_ARRAYSIZE(HistogramChannels));
    const auto& channel = m_Histogram[m_HistogramChannel];
    const float max = std::max(1.0f, *std::max_element(channel.begin(), channel.end()));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ChannelColors[m_HistogramChannel]);
    ImGui::PlotHistogram("##ChannelBins", channel.data(), static_cast<int>(channel.size()), 0, nullptr,
        0, max, {ImGui::GetContentRegionAvail().x, 56});
    ImGui::PopStyleColor();
}

} // namespace gui
