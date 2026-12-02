#pragma once

#include "core/Document.h"
#include <array>

namespace core {

struct BrushParams {
    float size = 28.0f;
    float hardness = 0.75f;
    float opacity = 1.0f;
    std::array<float, 4> color{0.10f, 0.09f, 0.08f, 1.0f};
    bool erase = false;
};

class BrushEngine {
public:
    bool Begin(Document& document, const BrushParams& params, float x, float y);
    void Continue(float x, float y);
    void End(bool cancel = false);
    bool Active() const { return m_Document != nullptr; }

private:
    Rect Stamp(float x, float y);
    void Update(Rect changed);

    Document* m_Document = nullptr;
    Raster* m_Target = nullptr;
    RasterSnapshot m_Before;
    BrushParams m_Params;
    Rect m_Clip, m_Visible;
    PixelMap m_ToCanvas, m_ToLayer;
    float m_LastX = 0, m_LastY = 0, m_UntilNext = 0;
    bool m_Changed = false;
};

} // namespace core
