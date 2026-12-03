#pragma once

#include "render2d/Compositor.h"

namespace gui {

// View-only, bounded proof of the last settled document state. The source
// canvas remains editable alongside this dock and is never changed by it.
class PrintroomProof {
public:
    static constexpr const char* WindowTitle = "Print proof";
    void Render(bool& open, const core::Document* document, bool busy);
    void Suspend();
private:
    struct Source {
        const core::Document* document = nullptr;
        std::uint64_t stackRevision = 0, historyRevision = 0;
        bool operator==(const Source&) const = default;
    };

    void Observe(const core::Document* document, double now);
    void RefreshTexture();
    void Update(const core::Document& document, bool busy, double now);
    void DrawPage(int sourceWidth, int sourceHeight);

    std::unique_ptr<render2d::Compositor> m_Compositor;
    render2d::CompositePreview m_Snapshot;
    gfx::Texture m_Texture;
    Source m_Current, m_Pending, m_Captured, m_Attempted;
    double m_Changed = 0;
    const char* m_Error = nullptr;
    int m_Threshold = 128;
    float m_Margin = 10;
    bool m_Landscape = false, m_InkMode = false;
};

} // namespace gui
