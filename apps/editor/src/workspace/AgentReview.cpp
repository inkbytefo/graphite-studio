#include "gui/Workspace.h"
#include "gui/NativeAccessibility.h"
#include "gui/Theme.h"
#include <algorithm>

namespace gui {

void Workspace::TickAgent() {
    if (!m_Live) return;
    const bool stable = !m_Canvas.Busy() && !m_Canvas.Cropping() && !m_Canvas.Transforming() && !m_Property.layer;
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
        for (int i = 0; i < 2; ++i) {
            ImGui::PushID(i);
            if (i) ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextUnformatted(i ? "After" : "Before");
            const auto& preview = i ? review->after : review->before;
            const float scale = std::min(width / preview.width, height / preview.height);
            const ImVec2 image{preview.width * scale, preview.height * scale};
            const auto box = ImGui::GetCursorScreenPos();
            const ImVec2 top{box.x + (width - image.x) * 0.5f, box.y + (height - image.y) * 0.5f};
            ImGui::Dummy({width, height});
            ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(preview.texture), top,
                {top.x + image.x, top.y + image.y});
            ImGui::EndGroup();
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::BeginDisabled(review->stale || m_Canvas.Busy() || m_Canvas.Cropping() || m_Canvas.Transforming() || m_Property.layer);
        if (AccessibleButton("Approve")) m_Live->Decide(true);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (AccessibleButton(review->stale ? "Dismiss" : "Decline")) m_Live->Decide(false);
    }
    ImGui::End();
}

} // namespace gui
