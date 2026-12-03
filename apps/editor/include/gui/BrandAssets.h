#pragma once

#include "gfx/Texture.h"
#include "core/Image.h"
#include "imgui.h"

namespace gui {

enum class Icon {
#define GRAPHITE_ICON(symbol, stem, label) symbol,
#include "icons/catalog.inc"
#undef GRAPHITE_ICON
    Count
};

class BrandAssets {
public:
    bool Init();
    static core::Image AppMark();

    void DrawIcon(Icon icon, ImVec2 center, float size, ImU32 tint) const;
    void DrawItemIcon(Icon icon, float size, ImU32 tint) const;
    void DrawWordmark() const;
    void DrawMark(ImDrawList& draw, ImVec2 start, ImVec2 end) const;
    void DrawStudy(ImDrawList& draw, ImVec2 start, ImVec2 end) const;
    void RenderLibrary(bool& open) const;

private:
    gfx::Texture m_Atlas, m_Wordmark, m_AppMark, m_Study;
    float m_WordmarkRatio = 1.0f;
    float m_StudyRatio = 1.0f;
};

} // namespace gui
