#include "gui/BrushStudioPreview.h"

#include "core/Document.h"
#include "gui/NativeAccessibility.h"
#include "gui/ThemeTokens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <numbers>
#include <utility>

namespace gui {
namespace {
constexpr int PadWidth = 384, PadHeight = 144;

std::unique_ptr<core::Document> Paper(int width, int height, bool swatches) {
    auto doc = core::Document::Create("Brush Studio paper", width, height, {237, 226, 205, 255});
    if (!doc) return {};
    doc->history = {};
    doc->history.Suspend();
    if (!swatches) return doc;

    // Coloured swatches give Smudge and Eraser a visible starting sample; the
    // user's test strokes and every library thumbnail use the shared BrushEngine.
    constexpr std::array<std::array<unsigned char, 4>, 3> palette{{
        {78, 106, 124, 255}, {163, 84, 65, 255}, {191, 143, 61, 255}
    }};
    auto& raster = *doc->layers.Selected()->image;
    const int left = width / 9, swatchWidth = width / 12, top = height / 6, bottom = height * 5 / 6;
    for (int y = top; y < bottom; ++y) {
        for (int i = 0; i < 3; ++i) {
            const int x0 = left + i * swatchWidth;
            for (int x = x0; x < x0 + swatchWidth; ++x)
                std::copy(palette[i].begin(), palette[i].end(),
                    raster.Pixels().begin() + (std::size_t(y) * width + x) * 4);
        }
    }
    raster.Changed({left, top, 3 * swatchWidth, bottom - top});
    return doc;
}
} // namespace

void BrushStudioPreview::CancelStroke() {
    if (m_PadEngine.Active()) m_PadEngine.End(true);
}

gfx::TextureView BrushStudioPreview::Thumbnail(const core::BrushDefinition& definition) {
    if (const auto it = m_Thumbnails.find(definition.id); it != m_Thumbnails.end()) return it->second.View();
    try {
        auto doc = Paper(ThumbnailWidth, ThumbnailHeight, definition.params.smudge || definition.params.erase);
        if (!doc) return {};
        auto brush = definition.params;
        brush.smudgeSource.reset();
        brush.size = std::clamp(brush.size * .55f, 2.0f, ThumbnailHeight - 10.0f);
        // The pad offers original document-scale dynamics. Scale distance-based
        // parameters consistently for the smaller library stroke display.
        brush.dynamics.grainScale = std::max(1.0f, brush.dynamics.grainScale * .55f);
        brush.dynamics.taperStart *= .55f;
        brush.dynamics.taperEnd *= .55f;
        core::BrushEngine engine;
        const float left = (brush.smudge || brush.erase) ? ThumbnailWidth / 9.0f + 2 : 12.0f;
        if (!engine.Begin(*doc, brush, left, ThumbnailHeight * .57f, .32f)) return {};
        for (int i = 1; i <= 80; ++i) {
            const float t = i / 80.0f;
            const float x = std::lerp(left, ThumbnailWidth - 12.0f, t);
            const float y = ThumbnailHeight * .52f + std::sin(t * 2.0f * std::numbers::pi_v<float>) * 6.0f;
            engine.Continue(x, y, .22f + .78f * std::sin(t * std::numbers::pi_v<float>));
        }
        engine.End();
        const auto& pixels = doc->layers.Selected()->image->Pixels();
        gfx::Texture texture;
        if (!texture.Create(ThumbnailWidth, ThumbnailHeight, gfx::PixelFormat::Rgba, gfx::Sampling::Linear) ||
            !texture.Upload(0, 0, ThumbnailWidth, ThumbnailHeight, pixels.data(), ThumbnailWidth * 4)) return {};
        return m_Thumbnails.emplace(definition.id, std::move(texture)).first->second.View();
    } catch (const std::exception&) {
        return {};
    }
}

void BrushStudioPreview::ResetPad(std::string& error) {
    CancelStroke();
    try {
        m_Pad = Paper(PadWidth, PadHeight, true);
        m_PadTextureRevision.reset();
    } catch (const std::exception&) {
        m_Pad.reset();
        error = "Could not allocate the brush test pad.";
    }
}

void BrushStudioPreview::RenderPad(const core::BrushDefinition& draft, std::string& error) {
    if (!m_Pad) ResetPad(error);
    if (!m_Pad) return;
    ImGui::TextUnformatted("TEST PAD");
    ImGui::SameLine();
    if (AccessibleButton("Clear pad")) ResetPad(error);
    ImGui::SameLine();
    ImGui::TextDisabled("Separate paper • never saved to your document");
    if (!m_Pad) return;
    ImGui::SetNextItemWidth(135);
    ImGui::SliderFloat("Test pressure", &m_PadPressure, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    NativeAccessibleItem("Test pressure", AccessibleRole::Slider);

    const ImVec2 size{std::max(50.0f, ImGui::GetContentRegionAvail().x), 119.0f};
    auto& raster = *m_Pad->layers.Selected()->image;
    const auto at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##BrushTestPad", size);
    NativeAccessibleItem("Independent brush test pad", AccessibleRole::Layer);
    if (m_PadEngine.Active() && ImGui::GetIO().AppFocusLost) m_PadEngine.End(true);
    const auto mouse = ImGui::GetIO().MousePos;
    const auto x = std::clamp((mouse.x - at.x) * PadWidth / size.x, 0.0f, PadWidth - .01f);
    const auto y = std::clamp((mouse.y - at.y) * PadHeight / size.y, 0.0f, PadHeight - .01f);
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        auto brush = draft.params;
        brush.smudgeSource.reset();
        m_PadEngine.Begin(*m_Pad, brush, x, y, m_PadPressure);
    }
    if (m_PadEngine.Active()) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_PadEngine.Continue(x, y, m_PadPressure);
        else m_PadEngine.End();
    }
    if (!m_PadTexture.View() && !m_PadTexture.Create(PadWidth, PadHeight, gfx::PixelFormat::Rgba, gfx::Sampling::Linear)) {
        ImGui::TextDisabled("Could not create a test pad texture.");
        return;
    }
    if (!m_PadTextureRevision || *m_PadTextureRevision != raster.Revision()) {
        const auto box = m_PadTextureRevision ? raster.ChangesSince(*m_PadTextureRevision)
            : core::Rect{0, 0, PadWidth, PadHeight};
        const auto offset = (std::size_t(box.y) * PadWidth + box.x) * 4;
        if (box.Empty() || m_PadTexture.Upload(box.x, box.y, box.w, box.h,
                raster.Pixels().data() + offset, PadWidth * 4))
            m_PadTextureRevision = raster.Revision();
    }
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 bottom{at.x + size.x, at.y + size.y};
    draw->AddRectFilled(at, bottom, ImGui::GetColorU32(theme::Editor::Canvas), 3);
    draw->AddImage(static_cast<ImTextureID>(m_PadTexture.UiId()), at, bottom);
    draw->AddRect(at, bottom, ImGui::GetColorU32(theme::Editor::Border), 3);
    ImGui::SetItemTooltip("Drag to test the current recipe at its native pixel size.");
}

} // namespace gui
