#pragma once
#include "core/Document.h"
#include <optional>

namespace core {

struct CompositePreview {
    int width = 0, height = 0;
    Bytes pixels;
};

using HistogramBins = std::array<std::uint32_t, 256>;
struct CompositeHistogram {
    HistogramBins luminance{}, red{}, green{}, blue{};
};

enum class PreviewFilter { Nearest, Linear };
struct LayerTransformPreview {
    std::uint64_t layer = 0;
    int x = 0, y = 0;
    AffineTransform affine;
    bool operator==(const LayerTransformPreview&) const = default;
};

class Compositor {
public:
    ~Compositor();
    bool Init();
    void Invalidate() { m_LastStack = nullptr; }
    GLuint Render(const LayerStack& stack, const LayerTransformPreview* preview = nullptr);
    std::optional<std::array<unsigned char, 4>> Sample(const LayerStack& stack, int x, int y);
    CompositePreview ReadPreview(const LayerStack& stack, int maxSide, PreviewFilter filter = PreviewFilter::Nearest);
    HistogramBins Histogram(const LayerStack& stack);
    CompositeHistogram HistogramRgb(const LayerStack& stack);
    Bytes ReadPixels(const LayerStack& stack, int first = 0, int last = -1);
    bool Export(const LayerStack& stack, const std::filesystem::path& path, bool replace = true);
    bool Merge(Document& document, bool visible);
    bool RasterizeGroup(Document& document, std::uint64_t id);
    CompositePreview PreviewUngroup(const Document& document, std::uint64_t id, int maxSide);

private:
    struct Surface {
        GLTexture targets[2];
        GLFramebuffer framebuffers[2];
        int width = 0, height = 0, front = 0;
    };
    bool BeginSurface(Surface& surface, int width, int height);
    void Draw(Surface& surface, const LayerProperties& props, GLuint content, GLuint mask, bool preserveAlpha);
    bool DrawLayer(const LayerStack& stack, const Layer& layer, int depth, bool preserveAlpha,
                   const LayerTransformPreview* preview, bool isolateBase = false);
    bool DrawChildren(const LayerStack& stack, std::uint64_t parent, int depth, int first, int last,
                      const LayerTransformPreview* preview);
    GLuint Compose(const LayerStack& stack, int first, int last, const LayerTransformPreview* preview = nullptr,
                   std::uint64_t parent = 0, const Layer* isolated = nullptr);
    Bytes ReadTexture(GLuint texture, const LayerStack& stack);

    std::array<Surface, LayerStack::MaxGroupDepth * 2 + 3> m_Surfaces;
    GLVertexArray m_Vao;
    GLTexture m_PreviewTarget;
    GLFramebuffer m_PreviewFramebuffer;
    int m_PreviewWidth = 0, m_PreviewHeight = 0;
    GLuint m_Program = 0, m_Rendered = 0;
    const LayerStack* m_LastStack = nullptr;
    std::uint64_t m_LastRevision = 0;
    std::optional<LayerTransformPreview> m_LastPreview;
};

} // namespace core
