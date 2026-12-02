#pragma once
#include "core/Document.h"
#include <optional>

namespace core {

struct CompositePreview {
    int width = 0, height = 0;
    Bytes pixels;
};

class Compositor {
public:
    ~Compositor();
    bool Init();
    void Invalidate() { m_LastStack = nullptr; }
    GLuint Render(const LayerStack& stack);
    std::optional<std::array<unsigned char, 4>> Sample(const LayerStack& stack, int x, int y);
    CompositePreview ReadPreview(const LayerStack& stack, int maxSide);
    std::array<std::uint32_t, 256> Histogram(const LayerStack& stack);
    Bytes ReadPixels(const LayerStack& stack, int first = 0, int last = -1);
    bool Export(const LayerStack& stack, const std::filesystem::path& path, bool replace = true);
    bool Merge(Document& document, bool visible);

private:
    bool EnsureTargets(int width, int height);
    GLuint Compose(const LayerStack& stack, int first, int last);

    GLTexture m_Targets[2];
    GLFramebuffer m_Framebuffers[2];
    GLVertexArray m_Vao;
    GLTexture m_PreviewTarget;
    GLFramebuffer m_PreviewFramebuffer;
    int m_PreviewWidth = 0, m_PreviewHeight = 0;
    GLuint m_Program = 0, m_Rendered = 0;
    int m_Width = 0, m_Height = 0;
    const LayerStack* m_LastStack = nullptr;
    std::uint64_t m_LastRevision = 0;
};

} // namespace core
