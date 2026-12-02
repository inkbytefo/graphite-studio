#pragma once
#include "core/Document.h"
#include <optional>

namespace core {

class Compositor {
public:
    ~Compositor();
    bool Init();
    void Invalidate() { m_LastStack = nullptr; }
    GLuint Render(const LayerStack& stack);
    std::optional<std::array<unsigned char, 4>> Sample(const LayerStack& stack, int x, int y);
    Bytes ReadPixels(const LayerStack& stack, int first = 0, int last = -1);
    bool Export(const LayerStack& stack, const std::filesystem::path& path, bool replace = true);
    bool Merge(Document& document, bool visible);

private:
    bool EnsureTargets(int width, int height);
    GLuint Compose(const LayerStack& stack, int first, int last);

    GLTexture m_Targets[2];
    GLFramebuffer m_Framebuffers[2];
    GLVertexArray m_Vao;
    GLuint m_Program = 0, m_Rendered = 0;
    int m_Width = 0, m_Height = 0;
    const LayerStack* m_LastStack = nullptr;
    std::uint64_t m_LastRevision = 0;
};

} // namespace core
