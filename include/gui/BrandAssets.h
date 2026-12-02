#pragma once

#include "core/GLWrappers.h"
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
    void RenderLibrary(bool& open) const;

private:
    core::GLTexture m_Atlas, m_Wordmark, m_AppMark;
};

class StartupScreen {
public:
    bool Init();
    void Render(float progress) const;

private:
    core::GLTexture m_Study, m_Mark;
};

} // namespace gui
