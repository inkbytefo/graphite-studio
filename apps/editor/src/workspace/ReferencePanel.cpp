#include "gui/ReferencePanel.h"

#include "core/Document.h"
#include "core/Image.h"
#include "gui/NativeAccessibility.h"
#include "gui/ThemeTokens.h"
#include "platform/FileDialogs.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace gui {
namespace {

constexpr const char* PathDialog = "Open reference by path";
constexpr std::uintmax_t MaxEncodedBytes = 16ULL * 1024 * 1024;

// A bounded box filter avoids ringing and averages transparent edges without
// tinting them with the RGB of fully transparent pixels.
std::vector<unsigned char> Downsample(const core::Image& image, int width, int height) {
    const auto* input = image.GetPixels();
    const int sourceW = image.GetWidth(), sourceH = image.GetHeight();
    std::vector<unsigned char> out(std::size_t(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        const int top = y * sourceH / height;
        const int bottom = (y + 1) * sourceH / height;
        for (int x = 0; x < width; ++x) {
            const int left = x * sourceW / width;
            const int right = (x + 1) * sourceW / width;
            std::array<unsigned int, 4> sum{};
            for (int py = top; py < bottom; ++py) {
                const auto* pixel = input + (std::size_t(py) * sourceW + left) * 4;
                for (int px = left; px < right; ++px, pixel += 4) {
                    for (int c = 0; c < 3; ++c) sum[c] += unsigned(pixel[c]) * pixel[3];
                    sum[3] += pixel[3];
                }
            }
            auto* dst = out.data() + (std::size_t(y) * width + x) * 4;
            const auto samples = unsigned(bottom - top) * unsigned(right - left);
            for (int c = 0; c < 3; ++c)
                dst[c] = sum[3] ? static_cast<unsigned char>((sum[c] + sum[3] / 2) / sum[3]) : 0;
            dst[3] = static_cast<unsigned char>((sum[3] + samples / 2) / samples);
        }
    }
    return out;
}

void ErrorText(const std::string& text) {
    if (text.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::Editor::TextError);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

} // namespace

bool ReferencePanel::Load(std::string_view text) {
    try {
        const auto path = core::PathFromText(text);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec) || ec) {
            m_Error = "Choose an existing local image file.";
            return false;
        }
        const auto length = std::filesystem::file_size(path, ec);
        if (ec || length == 0 || length > MaxEncodedBytes) {
            m_Error = "Reference files must be between 1 byte and 16 MB.";
            return false;
        }
        std::vector<unsigned char> bytes(static_cast<std::size_t>(length));
        std::ifstream in(path, std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            m_Error = "Could not read the reference image.";
            return false;
        }
        core::Image image;
        if (!image.LoadFromMemory(bytes, MaxDecodeSide)) {
            m_Error = "Could not decode the image. Use a supported image up to 4096 px per side.";
            return false;
        }
        const int sourceWidth = image.GetWidth(), sourceHeight = image.GetHeight();
        const auto largestSide = std::max(sourceWidth, sourceHeight);
        if (largestSide > MaxDecodeSide) {
            m_Error = "Reference images must be no larger than 4096 px per side.";
            return false;
        }
        const float scale = std::min(1.0f, float(MaxPreviewSide) / largestSide);
        const int width = std::max(1, static_cast<int>(std::lround(sourceWidth * scale)));
        const int height = std::max(1, static_cast<int>(std::lround(sourceHeight * scale)));
        const auto smaller = scale < 1.0f ? Downsample(image, width, height) : std::vector<unsigned char>{};
        const auto* pixels = smaller.empty() ? image.GetPixels() : smaller.data();
        auto name = core::PathText(path.filename());
        gfx::Texture texture;
        if (!texture.Create(width, height, gfx::PixelFormat::Rgba, gfx::Sampling::Linear) ||
            !texture.Upload(0, 0, width, height, pixels, std::size_t(width) * 4)) {
            m_Error = "Could not allocate the reference preview.";
            return false;
        }

        // Only replace the current reference once the entire new load succeeds.
        m_Texture = std::move(texture);
        m_SourceWidth = sourceWidth;
        m_SourceHeight = sourceHeight;
        m_Name = std::move(name);
        m_Error.clear();
        ResetView();
        return true;
    } catch (const std::exception&) {
        m_Error = "Could not load the reference image.";
        return false;
    }
}

void ReferencePanel::ResetView() {
    m_Zoom = 1.0f;
    m_PanX = 0.0f;
    m_PanY = 0.0f;
}

void ReferencePanel::Clear() {
    m_Texture.Reset();
    m_SourceWidth = m_SourceHeight = 0;
    m_Name.clear();
    m_Error.clear();
    m_Path.fill(0);
    ResetView();
}

void ReferencePanel::ShowPathDialog() {
    m_Path.fill(0);
    m_Error.clear();
    ImGui::OpenPopup(PathDialog);
}

void ReferencePanel::RenderPathDialog() {
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    const float width = std::clamp(viewport->WorkSize.x - 26.0f, 240.0f, 525.0f);
    ImGui::SetNextWindowSize({width, 0}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(PathDialog, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextWrapped("Enter the path to a local reference image.");
    ImGui::TextDisabled("The image is not part of your project or exports.");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1.0f);
    const bool enter = ImGui::InputTextWithHint("##ReferencePath", "Local image path", m_Path.data(), m_Path.size(),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    NativeAccessibleItem("Local reference image path", AccessibleRole::Entry);
    ErrorText(m_Error);
    if ((AccessibleButton("Open image", {115, 0}, "Load reference image") || enter) && m_Path[0]) {
        if (Load(m_Path.data())) {
            m_Path.fill(0);
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (AccessibleButton("Cancel", {}, "Cancel opening reference") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_Path.fill(0);
        m_Error.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void ReferencePanel::RenderImage() {
    const auto room = ImGui::GetContentRegionAvail();
    if (room.x < 1.0f || room.y < 1.0f) return;
    const auto at = ImGui::GetCursorScreenPos();
    const ImVec2 end{at.x + room.x, at.y + room.y};
    const ImVec2 center{at.x + room.x * 0.5f, at.y + room.y * 0.5f};

    ImGui::InvisibleButton("##ReferenceViewport", room,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const auto& io = ImGui::GetIO();
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        const float next = std::clamp(m_Zoom * std::pow(1.2f, io.MouseWheel), 0.15f, 16.0f);
        const float factor = next / m_Zoom;
        m_PanX = (io.MousePos.x - center.x) * (1.0f - factor) + m_PanX * factor;
        m_PanY = (io.MousePos.y - center.y) * (1.0f - factor) + m_PanY * factor;
        m_Zoom = next;
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Left) ||
            ImGui::IsMouseDragging(ImGuiMouseButton_Middle))) {
        m_PanX += io.MouseDelta.x;
        m_PanY += io.MouseDelta.y;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }

    const float fit = std::min(room.x / m_SourceWidth, room.y / m_SourceHeight);
    const float halfW = m_SourceWidth * fit * m_Zoom * 0.5f;
    const float halfH = m_SourceHeight * fit * m_Zoom * 0.5f;
    m_PanX = std::clamp(m_PanX, -(room.x * 0.4f + halfW), room.x * 0.4f + halfW);
    m_PanY = std::clamp(m_PanY, -(room.y * 0.4f + halfH), room.y * 0.4f + halfH);
    const ImVec2 top{center.x + m_PanX - halfW, center.y + m_PanY - halfH};
    const ImVec2 bottom{top.x + halfW * 2.0f, top.y + halfH * 2.0f};

    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(at, end, true);
    draw->AddRectFilled(at, end, ImGui::GetColorU32(theme::Editor::Canvas));
    draw->AddImage(static_cast<ImTextureID>(m_Texture.UiId()), top, bottom);
    draw->PopClipRect();
}

void ReferencePanel::Render(bool& open) {
    if (!open) return;
    ImGui::SetNextWindowSize({325, 425}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(WindowTitle, &open, ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        return;
    }

    const bool loaded = bool(m_Texture.View());
    if (AccessibleButton(loaded ? "Replace" : "Open image", {}, loaded ? "Replace reference image" : "Open reference image")) {
        m_Error.clear();
#ifdef _WIN32
        const auto path = platform::ChooseFile(platform::DialogMode::Open);
        if (!path.empty()) Load(path);
#else
        ShowPathDialog();
#endif
    }
#ifdef _WIN32
    ImGui::SameLine();
    if (AccessibleButton("Path...", {}, "Open reference by path")) ShowPathDialog();
#endif
    if (loaded) {
        ImGui::SameLine();
        if (AccessibleButton("Clear", {}, "Clear reference image")) Clear();
    }
    if (!ImGui::IsPopupOpen(PathDialog)) ErrorText(m_Error);
    RenderPathDialog();

    if (m_Texture.View()) {
        ImGui::TextWrapped("%s", m_Name.c_str());
        ImGui::TextDisabled("%d × %d px", m_SourceWidth, m_SourceHeight);
        if (AccessibleButton("Fit", {}, "Fit reference image")) ResetView();
        ImGui::SetItemTooltip("Fit and center the reference. Drag to pan or scroll to zoom.");
        ImGui::SameLine();
        if (AccessibleButton("-", {}, "Zoom out reference image")) m_Zoom = std::max(0.15f, m_Zoom / 1.2f);
        ImGui::SameLine();
        if (AccessibleButton("+", {}, "Zoom in reference image")) m_Zoom = std::min(16.0f, m_Zoom * 1.2f);
        ImGui::SameLine();
        ImGui::TextDisabled("%d%% of fit", static_cast<int>(std::lround(m_Zoom * 100)));
        RenderImage();
    } else {
        ImGui::TextWrapped("Open an image to keep it beside the canvas. It stays out of your document and exports.");
    }
    ImGui::End();
}

} // namespace gui
