#pragma once
#include "core/Document.h"
#include "render2d/RasterTextures.h"
#include <optional>
#include <unordered_map>

namespace render2d {

struct CompositePreview {
    int width = 0, height = 0;
    core::Bytes pixels;
};

using HistogramBins = std::array<std::uint32_t, 256>;
struct CompositeHistogram {
    HistogramBins luminance{}, red{}, green{}, blue{};
};

// CPU-only encoder and staged writer; suitable for a worker after GPU readback.
bool WriteCompositeFile(CompositePreview preview, int ppi, const std::filesystem::path& path,
                        std::string& error, bool replace = true, const core::TransferCallback& callback = {});

enum class PreviewFilter { Nearest, Linear };
struct LayerTransformPreview {
    std::uint64_t layer = 0;
    int x = 0, y = 0;
    core::AffineTransform affine;
    bool operator==(const LayerTransformPreview&) const = default;
};

class CompositePass;
class Compositor {
public:
    // RGBA8 compositor scratch, excluding source rasters/history/driver bookkeeping.
    static constexpr std::size_t DefaultScratchLimit = 512ULL * 1024 * 1024;
    static constexpr int DefaultTileEdge = 512;
    explicit Compositor(std::size_t scratchLimit = DefaultScratchLimit, int tileEdge = DefaultTileEdge);
    ~Compositor();
    bool Init();
    RasterTextures& SourceTextures() { return m_SourceTextures; }
    std::size_t ScratchBytes() const;
    std::string_view Error() const { return m_Error; }
    void Invalidate() { m_LastStack = nullptr; }
    gfx::TextureView Render(const core::LayerStack& stack, const LayerTransformPreview* preview = nullptr);
    // Use only on a dedicated preview compositor. The original stack stays immutable;
    // unchanged sources reuse the live compositor's texture cache on the device thread.
    gfx::TextureView RenderRasterPreview(const core::LayerStack& stack, std::uint64_t layer,
                                        bool mask, const core::Raster& raster, RasterTextures& shared);
    std::optional<std::array<unsigned char, 4>> Sample(const core::LayerStack& stack, int x, int y);
    CompositePreview ReadPreview(const core::LayerStack& stack, int maxSide, PreviewFilter filter = PreviewFilter::Nearest);
    // Call from the BGFX device owner thread. A discarded transfer occupies its slot
    // until PollAsyncPreview sees the fence complete. No core::LayerStack is retained.
    bool BeginAsyncPreview(const core::LayerStack& stack, int maxSide, PreviewFilter filter = PreviewFilter::Nearest);
    bool AsyncPreviewPending() const { return m_ReadyFrame != UINT32_MAX; }
    void CancelAsyncPreview() { if (AsyncPreviewPending()) m_DiscardPreview = true; }
    std::optional<CompositePreview> PollAsyncPreview();
    HistogramBins Histogram(const core::LayerStack& stack);
    CompositeHistogram HistogramRgb(const core::LayerStack& stack);
    core::Bytes ReadPixels(const core::LayerStack& stack, int first = 0, int last = -1);
    core::Bytes ReadRendered(gfx::TextureView texture, int width, int height);
    bool Export(const core::LayerStack& stack, const std::filesystem::path& path, bool replace = true);
    bool Merge(core::Document& document, bool visible);
    bool RasterizeGroup(core::Document& document, std::uint64_t id);
    CompositePreview PreviewUngroup(const core::Document& document, std::uint64_t id, int maxSide);

private:
    struct Surface {
        gfx::Surface targets[2];
        int width = 0, height = 0, front = 0;
    };
    struct StitchedOutput {
        gfx::Texture texture;
        int width = 0, height = 0;
    };
    struct PreviewSurface { gfx::TextureView texture; core::Rect bounds; };
    using ChildLists = std::unordered_map<std::uint64_t, std::vector<int>>;
    std::optional<PreviewSurface> PreparePreview(const core::LayerStack& stack, int maxSide, PreviewFilter filter);
    void ReleasePreview();
    void ReleasePreviewTransfer();
    bool CanAllocateScratch(std::size_t bytes) const;
    bool BeginSurface(int depth);
    bool PrepareStitchedOutput(int width, int height);
    void Draw(Surface& surface, const core::LayerProperties& props, gfx::TextureView content, gfx::TextureView mask,
              bool preserveAlpha, bool tiledContent);
    bool DrawLayer(const core::LayerStack& stack, const ChildLists& children, const core::Layer& layer,
                   int depth, bool preserveAlpha, const LayerTransformPreview* preview, bool isolateBase = false);
    bool DrawChildren(const core::LayerStack& stack, const ChildLists& children, std::uint64_t parent,
                      int depth, int first, int last, const LayerTransformPreview* preview);
    gfx::TextureView Compose(const core::LayerStack& stack, int first, int last, const LayerTransformPreview* preview = nullptr,
                   std::uint64_t parent = 0, const core::Layer* isolated = nullptr);
    core::Bytes ReadTexture(gfx::TextureView texture, core::Rect bounds);

    struct RasterPreview {
        std::uint64_t layer;
        bool mask;
        const core::Raster& raster;
        RasterTextures& shared;
    };
    const RasterPreview* m_RasterPreview = nullptr; // Scoped to RenderRasterPreview.
    RasterTextures m_SourceTextures;
    std::vector<gfx::Texture> m_VectorTiles;
    std::size_t m_VectorTileBytes = 0;
    std::size_t m_ScratchLimit;
    int m_TileEdge;
    int m_TileWidth = 0, m_TileHeight = 0, m_UsedSurfaces = 0;
    std::string_view m_Error;
    std::array<Surface, core::LayerStack::MaxGroupDepth * 2 + 3> m_Surfaces;
    StitchedOutput m_Stitched;
    std::unique_ptr<CompositePass> m_Pass;
    gfx::Surface m_PreviewTarget;
    gfx::Texture m_PreviewTransfer;
    gfx::TextureView m_Rendered;
    core::Bytes m_Readback;
    std::uint32_t m_ReadyFrame = UINT32_MAX;
    core::Rect m_TransferBounds;
    bool m_DiscardPreview = false;
    int m_PreviewWidth = 0, m_PreviewHeight = 0;
    core::Rect m_Tile;
    int m_CanvasWidth = 0, m_CanvasHeight = 0;
    const core::LayerStack* m_LastStack = nullptr;
    std::uint64_t m_LastRevision = 0;
    std::optional<LayerTransformPreview> m_LastPreview;
};

} // namespace render2d
