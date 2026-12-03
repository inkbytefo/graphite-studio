#include "gui/PrintroomProof.h"
#include "gui/NativeAccessibility.h"
#include "gui/PrintroomProofMath.h"

namespace gui {
namespace {
constexpr int ProofSize = 480;
constexpr std::size_t ProofScratchBudget = 80ULL * 1024 * 1024;
constexpr double SettleSeconds = .18;
constexpr float MinAvailableHeight = 64.f;
}

void PrintroomProof::Observe(const core::Document* document, double now) {
    const Source next{document, document ? document->layers.Revision() : 0,
                      document ? document->history.CurrentRevision() : 0};
    if (m_Current == next) return;
    if (next.document != m_Current.document) {
        m_Snapshot = {};
        m_Texture.Reset();
        m_Captured = {};
    }
    m_Current = next;
    m_Changed = now;
    m_Error = nullptr;
}

void PrintroomProof::Suspend() {
    Observe(nullptr, 0);
    m_Attempted = {};
    if (!m_Compositor) return;
    if (m_Compositor->AsyncPreviewPending()) {
        m_Compositor->CancelAsyncPreview();
        m_Compositor->PollAsyncPreview();
    }
    if (!m_Compositor->AsyncPreviewPending()) {
        m_Compositor.reset();
        m_Pending = {};
    }
}

void PrintroomProof::RefreshTexture() {
    if (m_Snapshot.pixels.empty()) return;
    core::Bytes gray(m_Snapshot.pixels.size() / 4);
    for (std::size_t i = 0; i < gray.size(); ++i) {
        const auto* px = m_Snapshot.pixels.data() + i * 4;
        auto tone = proof::PaperTone(px[0], px[1], px[2], px[3]);
        if (m_InkMode) tone = proof::InkTone(tone, static_cast<unsigned>(m_Threshold));
        gray[i] = tone;
    }
    gfx::Texture texture;
    const auto sampling = m_InkMode ? gfx::Sampling::Nearest : gfx::Sampling::Linear;
    if (!texture.Create(m_Snapshot.width, m_Snapshot.height, gfx::PixelFormat::Gray, sampling) ||
        !texture.Upload(0, 0, m_Snapshot.width, m_Snapshot.height, gray.data(), m_Snapshot.width)) {
        m_Error = "Could not upload the proof preview.";
        return;
    }
    m_Texture = std::move(texture);
    m_Error = nullptr;
}

void PrintroomProof::Update(const core::Document& document, bool busy, double now) {
    Observe(&document, now);
    if (busy) { m_Changed = now; return; }
    if (m_Compositor && m_Compositor->AsyncPreviewPending()) {
        auto preview = m_Compositor->PollAsyncPreview();
        if (preview && m_Pending == m_Current) {
            if (preview->width <= 0 || preview->height <= 0 ||
                preview->pixels.size() != std::size_t(preview->width) * preview->height * 4) {
                m_Error = "The renderer did not produce a proof image.";
                return;
            }
            m_Captured = m_Current;
            m_Snapshot = std::move(*preview);
            RefreshTexture();
        }
        return;
    }
    if (m_Attempted == m_Current || now - m_Changed < SettleSeconds) return;
    m_Attempted = m_Current;
    if (!m_Compositor) {
        auto compositor = std::make_unique<render2d::Compositor>(ProofScratchBudget);
        if (!compositor->Init()) {
            m_Error = "Could not start the print-proof renderer.";
            return;
        }
        m_Compositor = std::move(compositor);
    }
    m_Compositor->SourceTextures().Collect();
    m_Compositor->Invalidate();
    if (!m_Compositor->BeginAsyncPreview(document.layers, ProofSize, render2d::PreviewFilter::Linear)) {
        m_Error = "Could not prepare the proof within its GPU memory limit.";
        return;
    }
    m_Pending = m_Current;
}

void PrintroomProof::DrawPage(int sourceWidth, int sourceHeight) {
    const ImVec2 room = ImGui::GetContentRegionAvail();
    if (room.x <= 8) return;
    const auto page = proof::FitA4(sourceWidth, sourceHeight, m_Landscape, m_Margin);
    const float wScale = (room.x - 8.0f) / page.width;
    const float hScale = std::max(MinAvailableHeight, room.y - 6.0f) / page.height;
    const float scale = std::min(wScale, hScale);
    const ImVec2 size{page.width * scale, page.height * scale};
    auto at = ImGui::GetCursorScreenPos();
    at.x += (room.x - size.x) * .5f;
    const ImVec2 end{at.x + size.x, at.y + size.y};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, end, IM_COL32_WHITE);
    if (m_Texture.View()) {
        const ImVec2 min{at.x + page.art.x * scale, at.y + page.art.y * scale};
        const ImVec2 max{min.x + page.art.w * scale, min.y + page.art.h * scale};
        draw->AddImage(static_cast<ImTextureID>(m_Texture.UiId()), min, max);
    }
    draw->AddRect(at, end, ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::Dummy(size);
}

void PrintroomProof::Render(bool& open, const core::Document* document, bool busy) {
    ImGui::SetNextWindowSize({325, 495}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(WindowTitle, &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    if (!document) {
        Suspend();
        ImGui::TextWrapped("Open a document to compare the editable canvas with a paper proof.");
        ImGui::End();
        return;
    }

    const double now = ImGui::GetTime();
    Update(*document, busy, now);
    const auto bounds = document->layers.CanvasBounds();
    const auto ppi = document->layers.ResolutionPpi();
    const bool toggle = AccessibleCheckbox("Ink threshold", &m_InkMode);
    bool adjust = false;
    if (m_InkMode) {
        ImGui::SetNextItemWidth(-1);
        adjust = ImGui::SliderInt("##InkThreshold", &m_Threshold, 0, 255, "Threshold: %d");
        NativeAccessibleItem("Ink cutoff", AccessibleRole::Slider);
    }
    if (toggle || adjust) RefreshTexture();
    AccessibleCheckbox("Landscape", &m_Landscape);
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##PageMargins", &m_Margin, 0.f, 35.f, "Margins: %.0f mm");
    NativeAccessibleItem("Proof page margins", AccessibleRole::Slider);
    const auto page = proof::FitA4(bounds.w, bounds.h, m_Landscape, m_Margin);
    ImGui::Text("A4: %.0f x %.0f mm", page.width, page.height);
    ImGui::Text("Fitted area: %.1f x %.1f mm", page.art.w, page.art.h);
    const bool compact = ImGui::GetWindowHeight() < 390.0f;
    if (!compact) ImGui::TextDisabled("Source: %d x %d px / %d ppi", bounds.w, bounds.h, ppi);
    if (m_Error) {
        ImGui::TextWrapped("%s", m_Error);
        if (AccessibleButton("Retry proof")) m_Attempted = {};
    } else if (m_Captured != m_Current || !m_Texture.View()) {
        ImGui::TextDisabled("Updating proof...");
    }
    if (compact) {
        ImGui::TextDisabled("Screen preview only");
        ImGui::SetItemTooltip("Source: %d x %d px / %d ppi. Does not edit, export or calibrate print size.",
            bounds.w, bounds.h, ppi);
    } else ImGui::TextWrapped("Screen preview only. Does not edit, export or calibrate print size.");
    DrawPage(bounds.w, bounds.h);
    ImGui::End();
}

} // namespace gui
