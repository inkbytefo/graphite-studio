#include "gui/Workspace.h"
#include "gui/ThemeTokens.h"
#include "core/GroupOperations.h"
#include <algorithm>

namespace gui {
namespace {

bool Upload(gfx::Texture& texture, const render2d::CompositePreview& frame) {
    return texture.Create(frame.width, frame.height, gfx::PixelFormat::Rgba, gfx::Sampling::Linear) &&
        texture.Upload(0, 0, frame.width, frame.height, frame.pixels.data(), std::size_t(frame.width) * 4);
}

void DrawPreview(const char* label, const gfx::Texture& texture, int width, int height, float areaWidth) {
    ImGui::BeginGroup();
    ImGui::TextUnformatted(label);
    constexpr float AreaHeight = 180.0f;
    const float scale = std::min(areaWidth / width, AreaHeight / height);
    const auto p = ImGui::GetCursorScreenPos();
    const ImVec2 a{p.x + (areaWidth - width * scale) * 0.5f, p.y + (AreaHeight - height * scale) * 0.5f};
    const ImVec2 b{a.x + width * scale, a.y + height * scale};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(a, b, ImGui::GetColorU32(theme::Editor::Canvas));
    draw->AddImage(static_cast<ImTextureID>(texture.UiId()), a, b);
    ImGui::Dummy({areaWidth, AreaHeight});
    ImGui::EndGroup();
}

} // namespace

void Workspace::BeginUngroup(const core::Document& doc, std::uint64_t group) {
    auto& compositor = m_Canvas.Composite();
    const auto before = compositor.ReadPreview(doc.layers, 420);
    const auto after = compositor.PreviewUngroup(doc, group, 420);
    if (before.pixels.empty() || after.pixels.empty() || before.width != after.width || before.height != after.height) {
        Report("Could not prepare the ungroup preview. The document was not changed.", true);
        return;
    }
    UngroupPreview draft;
    draft.tab = m_Current;
    draft.group = group;
    draft.revision = doc.layers.Revision();
    draft.width = before.width;
    draft.height = before.height;
    if (!Upload(draft.before, before) || !Upload(draft.after, after)) {
        Report("BGFX could not upload the ungroup preview.", true);
        return;
    }
    m_UngroupPreview = std::move(draft);
    m_ShowUngroup = true;
}

void Workspace::RenderUngroup() {
    constexpr auto title = "Review ungroup effects";
    if (std::exchange(m_ShowUngroup, false)) ImGui::OpenPopup(title);
    if (!m_UngroupPreview) return;
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(600.0f, viewport->WorkSize.x - 40), 0}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!ImGui::IsPopupOpen(title)) m_UngroupPreview.reset();
        return;
    }
    const auto& draft = *m_UngroupPreview;
    const auto* doc = Active();
    const bool stale = !doc || m_Current != draft.tab || doc->layers.Revision() != draft.revision;
    ImGui::TextWrapped("Ungroup keeps the child layers editable, but removes the group mask, opacity, visibility, "
                       "blend, and isolation. Rasterize to preserve the appearance as one layer.");
    const float width = std::max(1.0f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
    DrawPreview("Before", draft.before, draft.width, draft.height, width);
    ImGui::SameLine();
    DrawPreview("After ungroup", draft.after, draft.width, draft.height, width);
    ImGui::Separator();
    if (stale) ImGui::TextColored(theme::Editor::TextError, "The document changed. Close and reopen the preview.");
    bool close = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    ImGui::SameLine();
    ImGui::BeginDisabled(stale);
    if (ImGui::Button("Ungroup and discard effects")) {
        m_UngroupJob = UngroupJob{draft.tab, draft.group, draft.revision, false};
        close = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool rasterize = !stale && bool(core::PlanGroupRender(doc->layers, core::GroupRenderAction::Rasterize, draft.group));
    ImGui::BeginDisabled(!rasterize);
    if (ImGui::Button("Rasterize group")) {
        m_UngroupJob = UngroupJob{draft.tab, draft.group, draft.revision, true};
        close = true;
    }
    ImGui::EndDisabled();
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
} // namespace gui
