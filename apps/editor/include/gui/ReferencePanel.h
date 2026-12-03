#pragma once

#include "gfx/Texture.h"
#include <array>
#include <string>
#include <string_view>

namespace gui {

// Desktop-only image viewer. Its texture and view state never enter a document.
class ReferencePanel {
public:
    static constexpr const char* WindowTitle = "Reference image";
    void Render(bool& open);

private:
    static constexpr int MaxDecodeSide = 4096;
    static constexpr int MaxPreviewSide = 2048;

    bool Load(std::string_view path);
    void ResetView();
    void Clear();
    void ShowPathDialog();
    void RenderPathDialog();
    void RenderImage();

    gfx::Texture m_Texture;
    int m_SourceWidth = 0;
    int m_SourceHeight = 0;
    std::string m_Name;
    std::string m_Error;
    std::array<char, 4096> m_Path{};
    float m_Zoom = 1.0f;
    float m_PanX = 0.0f;
    float m_PanY = 0.0f;
};

} // namespace gui
