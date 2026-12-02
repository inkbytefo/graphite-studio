#include "gui/Workspace.h"
#include "gui/Theme.h"
#include <algorithm>

namespace gui {

void Workspace::TickAgent() {
    if (!m_Live) return;
    const bool stable = !m_Canvas.Busy() && !m_Property.layer;
    const bool canApprove = !m_QuitRequested && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    m_Live->Tick(Active(), m_Current, m_Canvas.Composite(), stable, canApprove);
    auto status = m_Live->TakeStatus();
    if (!status.empty()) Report(std::move(status));
}

void Workspace::RenderAgent() {
    auto* review = m_Live ? m_Live->Pending() : nullptr;
    if (!review) {
        m_HadAgentReview = false;
        return;
    }
    if (!m_HadAgentReview) ImGui::SetNextWindowFocus();
    m_HadAgentReview = true;
    ImGui::SetNextWindowSize({690, 435}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Agent review", nullptr, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextWrapped("%s", review->label.c_str());
        ImGui::TextDisabled("%zu operation%s", review->operations, review->operations == 1 ? "" : "s");
        if (review->stale) ImGui::TextColored(Gold, "Document changed. Dismiss and request a new preview.");
        const float width = std::max(1.0f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
        const float height = std::max(1.0f, ImGui::GetContentRegionAvail().y - 80.0f);
        const float scale = std::min(width / review->width, height / review->height);
        const ImVec2 image{review->width * scale, review->height * scale};
        for (int i = 0; i < 2; ++i) {
            ImGui::PushID(i);
            if (i) ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextUnformatted(i ? "After" : "Before");
            ImGui::Image(static_cast<ImTextureID>(i ? review->after : review->before), image);
            ImGui::EndGroup();
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::BeginDisabled(review->stale || m_Canvas.Busy() || m_Property.layer);
        if (ImGui::Button("Approve")) m_Live->Decide(true);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(review->stale ? "Dismiss" : "Decline")) m_Live->Decide(false);
    }
    ImGui::End();
}

} // namespace gui
