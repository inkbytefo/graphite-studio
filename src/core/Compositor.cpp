#include "core/Compositor.h"
#include "core/GroupOperations.h"
#include "core/DocumentCommands.h"
#include "core/Image.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <iostream>

#include "CompositePass.h"
#include "gfx/Device.h"

namespace core {
Compositor::Compositor(std::size_t limit, int edge)
    : m_ScratchLimit(limit), m_TileEdge(edge > 0 ? edge : DefaultTileEdge) {}

Compositor::~Compositor() { ReleasePreviewTransfer(); }

bool Compositor::Init() {
    if (!gfx::Ready()) return false;
    auto pass = std::make_unique<CompositePass>();
    if (!pass->Init()) return false;
    m_Pass = std::move(pass);
    return true;
}

std::size_t Compositor::ScratchBytes() const {
    std::size_t bytes = std::size_t(m_Stitched.width) * m_Stitched.height * 4 +
        std::size_t(m_PreviewWidth) * m_PreviewHeight * 4 +
        std::size_t(m_TransferBounds.w) * m_TransferBounds.h * 4;
    for (const auto& target : m_Surfaces)
        bytes += std::size_t(target.width) * target.height * 8;
    return bytes;
}

bool Compositor::CanAllocateScratch(std::size_t bytes) const {
    const auto used = ScratchBytes();
    return used <= m_ScratchLimit && bytes <= m_ScratchLimit - used;
}

void Compositor::ReleasePreview() {
    m_PreviewTarget.Reset();
    m_PreviewWidth = m_PreviewHeight = 0;
}

bool Compositor::BeginSurface(int depth) {
    auto& surface = m_Surfaces[depth];
    const int width = m_TileWidth, height = m_TileHeight;
    m_UsedSurfaces = std::max(m_UsedSurfaces, depth + 1);
    if (surface.width != width || surface.height != height) {
        surface = {};
        const std::size_t bytes = std::size_t(width) * height * 8;
        if (!CanAllocateScratch(bytes)) ReleasePreview();
        if (!CanAllocateScratch(bytes)) {
            m_Error = "GPU scratch memory limit reached. Reduce the canvas size or group nesting.";
            return false;
        }
        for (auto& target : surface.targets) {
            if (!target.Create(width, height)) {
                m_Error = "BGFX could not allocate a compositor surface.";
                surface = {};
                return false;
            }
        }
        surface.width = width;
        surface.height = height;
    }
    surface.front = 0;
    m_Pass->Clear(surface.targets[0], width, height);
    return true;
}

void Compositor::Draw(Surface& surface, const LayerProperties& props, gfx::TextureView content,
                      gfx::TextureView mask, bool preserveAlpha, bool tiledContent) {
    const int back = 1 - surface.front;
    m_Pass->Draw(surface.targets[back], surface.targets[surface.front].View(), content, mask,
                 props, m_Tile, m_CanvasWidth, m_CanvasHeight, preserveAlpha, tiledContent);
    surface.front = back;
}

bool Compositor::DrawLayer(const LayerStack& stack, const ChildLists& children, const Layer& layer,
                           int depth, bool preserveAlpha, const LayerTransformPreview* preview, bool isolateBase) {
    if (!layer.props.visible || layer.props.opacity <= 0 || (layer.image && !layer.image->HasCoverage()) ||
        (layer.mask && !layer.mask->HasCoverage())) return true;
    auto content = layer.image ? layer.image->Texture() : gfx::TextureView{};
    if (layer.image && !content) { m_Error = "BGFX raster upload failed."; return false; }
    if (layer.props.kind == LayerKind::Group) {
        if (!DrawChildren(stack, children, layer.id, depth + 1, 0, stack.Count(), preview)) return false;
        const auto& group = m_Surfaces[depth + 1];
        content = group.targets[group.front].View();
    }
    auto props = layer.props;
    if (preview && preview->layer == layer.id && layer.image) {
        props.x = preview->x;
        props.y = preview->y;
        props.affine = preview->affine;
    }
    if (isolateBase) props.blend = BlendMode::Normal;
    const auto mask = layer.mask ? layer.mask->Texture() : gfx::TextureView{};
    if (layer.mask && !mask) { m_Error = "BGFX mask upload failed."; return false; }
    Draw(m_Surfaces[depth], props, content, mask,
        preserveAlpha, layer.props.kind == LayerKind::Group);
    return true;
}

bool Compositor::DrawChildren(const LayerStack& stack, const ChildLists& groups, std::uint64_t parent,
                              int depth, int first, int last, const LayerTransformPreview* preview) {
    if (depth >= static_cast<int>(m_Surfaces.size())) return false;
    auto& surface = m_Surfaces[depth];
    if (!BeginSurface(depth)) return false;
    const auto siblings = groups.find(parent);
    if (siblings == groups.end()) return true;
    const auto& children = siblings->second;
    for (std::size_t i = 0; i < children.size();) {
        const int index = children[i++];
        const auto& layer = *stack.At(index);
        if (index < first || index >= last || layer.props.clipped) continue;
        const bool canClip = layer.props.kind == LayerKind::Raster || layer.props.kind == LayerKind::Group;
        if (!canClip || i == children.size() || children[i] >= last || !stack.At(children[i])->props.clipped) {
            if (!DrawLayer(stack, groups, layer, depth, false, preview)) return false;
            continue;
        }
        if (depth + 1 >= static_cast<int>(m_Surfaces.size())) return false;
        auto& clipping = m_Surfaces[depth + 1];
        if (!BeginSurface(depth + 1) || !DrawLayer(stack, groups, layer, depth + 1, false, preview, true))
            return false;
        while (i < children.size() && children[i] < last && stack.At(children[i])->props.clipped) {
            if (!DrawLayer(stack, groups, *stack.At(children[i++]), depth + 1, true, preview)) return false;
        }
        LayerProperties composite;
        composite.blend = layer.props.blend;
        Draw(surface, composite, clipping.targets[clipping.front].View(), {}, false, true);
    }
    return true;
}

bool Compositor::PrepareStitchedOutput(int width, int height) {
    if (m_Stitched.width == width && m_Stitched.height == height) return true;
    m_Stitched = {};
    const auto bytes = std::size_t(width) * height * 4;
    if (!CanAllocateScratch(bytes)) {
        ReleasePreview();
        for (auto& surface : m_Surfaces) surface = {};
    }
    if (!CanAllocateScratch(bytes)) {
        m_Error = "GPU scratch memory limit reached while preparing the output texture.";
        return false;
    }
    if (!m_Stitched.texture.Create(width, height, gfx::PixelFormat::Rgba,
                                   gfx::Sampling::Linear, BGFX_TEXTURE_BLIT_DST)) {
        m_Error = "BGFX could not allocate the compositor output texture.";
        return false;
    }
    m_Stitched.width = width;
    m_Stitched.height = height;
    return true;
}

gfx::TextureView Compositor::Compose(const LayerStack& stack, int first, int last, const LayerTransformPreview* preview,
                          std::uint64_t parent, const Layer* isolated) {
    m_Error = {};
    if (!m_Pass) {
        m_Error = "The BGFX compositor is not available.";
        return {};
    }
    const int width = stack.Width(), height = stack.Height();
    const int tileWidth = std::min(width, m_TileEdge), tileHeight = std::min(height, m_TileEdge);
    const bool stitch = width != tileWidth || height != tileHeight;
    if (m_TileWidth != tileWidth || m_TileHeight != tileHeight) {
        for (auto& surface : m_Surfaces) surface = {};
        ReleasePreview();
        m_TileWidth = tileWidth;
        m_TileHeight = tileHeight;
    }
    if (!stitch) m_Stitched = {};
    else if (!PrepareStitchedOutput(width, height)) return {};

    // Reuse the same stable sibling order across tiles instead of rescanning
    // the flat layer stack for each group on every tile.
    ChildLists children;
    for (int i = 0; i < stack.Count(); ++i) children[stack.At(i)->props.parent].push_back(i);
    m_CanvasWidth = width;
    m_CanvasHeight = height;
    m_UsedSurfaces = 0;
    auto& root = m_Surfaces[0];
    for (int y = 0; y < height; y += tileHeight) {
        for (int x = 0; x < width; x += tileWidth) {
            const int spanX = std::min(tileWidth, width - x), spanY = std::min(tileHeight, height - y);
            m_Tile = {x, y, tileWidth, tileHeight};
            const bool drawn = isolated
                ? BeginSurface(0) && DrawLayer(stack, children, *isolated, 0, false, preview, true)
                : DrawChildren(stack, children, parent, 0, first, last, preview);
            if (!drawn) {
                if (m_Error.empty()) m_Error = "The layer tree exceeds the compositor surface limit.";
                return {};
            }
            if (stitch) {
                const auto view = gfx::NextView();
                bgfx::blit(view, {.handle=m_Stitched.texture.View().handle,
                    .x=static_cast<std::uint16_t>(x), .y=static_cast<std::uint16_t>(y)},
                    {.handle=root.targets[root.front].View().handle,
                     .width=static_cast<std::uint16_t>(spanX), .height=static_cast<std::uint16_t>(spanY)});
            }
        }
    }
    for (auto i = m_UsedSurfaces; i < static_cast<int>(m_Surfaces.size()); ++i) m_Surfaces[i] = {};
    return stitch ? m_Stitched.texture.View() : root.targets[root.front].View();
}

gfx::TextureView Compositor::Render(const LayerStack& stack, const LayerTransformPreview* preview) {
    const auto key = preview ? std::optional(*preview) : std::nullopt;
    if (m_LastStack == &stack && m_LastRevision == stack.Revision() && m_LastPreview == key) {
        m_Error = {};
        return m_Rendered;
    }
    m_Rendered = Compose(stack, 0, stack.Count(), preview);
    if (m_Rendered) {
        m_LastStack = &stack;
        m_LastRevision = stack.Revision();
        m_LastPreview = key;
    } else Invalidate();
    return m_Rendered;
}

std::optional<std::array<unsigned char, 4>> Compositor::Sample(const LayerStack& stack, int x, int y) {
    if (x < 0 || y < 0 || x >= stack.Width() || y >= stack.Height()) return {};
    const auto bytes = ReadTexture(Render(stack), {x, y, 1, 1});
    if (bytes.empty()) return {};
    return std::array<unsigned char, 4>{bytes[0], bytes[1], bytes[2], bytes[3]};
}

Bytes Compositor::ReadPixels(const LayerStack& stack, int first, int last) {
    const auto texture = last < 0 ? Render(stack) : Compose(stack, first, last);
    if (last >= 0) Invalidate();
    return ReadRendered(texture, stack.Width(), stack.Height());
}

Bytes Compositor::ReadRendered(gfx::TextureView texture, int width, int height) {
    return ReadTexture(texture, {0, 0, width, height});
}

Bytes Compositor::ReadTexture(gfx::TextureView texture, Rect bounds) {
    if (!texture || bounds.Empty()) return {};
    const auto [x, y, w, h] = bounds;
    Bytes pixels(std::size_t(w) * h * 4);
    gfx::Texture staging;
    const auto ready = gfx::QueueRead(staging, texture, x, y, w, h, pixels.data());
    if (ready == UINT32_MAX) {
        m_Error = "BGFX could not arrange image readback.";
        return {};
    }
    gfx::Drain(ready);
    return pixels;
}

std::optional<Compositor::PreviewSurface> Compositor::PreparePreview(const LayerStack& stack, int maxSide, PreviewFilter filter) {
    if (maxSide <= 0) {
        m_Error = "Preview size must be positive.";
        return {};
    }
    const auto bounds = stack.CanvasBounds();
    const auto [left, top, width, height] = bounds;
    const double scale = std::min(1.0, double(maxSide) / std::max(width, height));
    const auto source = Render(stack);
    if (!source) return {};
    if (scale == 1.0) return PreviewSurface{source, bounds};
    const int smallWidth = std::max(1, int(width * scale));
    const int smallHeight = std::max(1, int(height * scale));
    if (smallWidth != m_PreviewWidth || smallHeight != m_PreviewHeight) {
        ReleasePreview();
        if (!CanAllocateScratch(std::size_t(smallWidth) * smallHeight * 4) ||
            !m_PreviewTarget.Create(smallWidth, smallHeight)) {
            m_Error = "BGFX could not allocate a preview surface within the scratch budget.";
            return {};
        }
        m_PreviewWidth = smallWidth;
        m_PreviewHeight = smallHeight;
    }
    m_Pass->Scale(m_PreviewTarget, source, bounds, stack.Width(), stack.Height(), smallWidth, smallHeight,
                  filter == PreviewFilter::Linear ? gfx::Sampling::Linear : gfx::Sampling::Nearest);
    return PreviewSurface{m_PreviewTarget.View(), {0, 0, smallWidth, smallHeight}};
}

CompositePreview Compositor::ReadPreview(const LayerStack& stack, int maxSide, PreviewFilter filter) {
    const auto surface = PreparePreview(stack, maxSide, filter);
    if (!surface) return {};
    return {surface->bounds.w, surface->bounds.h, ReadTexture(surface->texture, surface->bounds)};
}

void Compositor::ReleasePreviewTransfer() {
    if (AsyncPreviewPending()) gfx::Drain(m_ReadyFrame);
    m_ReadyFrame = UINT32_MAX;
    m_PreviewTransfer.Reset();
    m_Readback = {};
    m_TransferBounds = {};
    m_DiscardPreview = false;
}

bool Compositor::BeginAsyncPreview(const LayerStack& stack, int maxSide, PreviewFilter filter) {
    if (AsyncPreviewPending()) {
        m_Error = "A compositor preview transfer is still pending.";
        return false;
    }
    const auto surface = PreparePreview(stack, maxSide, filter);
    if (!surface) return false;
    const auto [x, y, w, h] = surface->bounds;
    const auto size = std::size_t(w) * h * 4;
    if (!CanAllocateScratch(size)) {
        m_Error = "GPU scratch memory limit reached while preparing the preview transfer.";
        return false;
    }
    try { m_Readback.resize(size); }
    catch (const std::exception&) {
        m_Error = "Could not allocate CPU memory for the BGFX preview.";
        return false;
    }
    m_ReadyFrame = gfx::QueueRead(m_PreviewTransfer, surface->texture, x, y, w, h, m_Readback.data());
    if (!AsyncPreviewPending()) {
        ReleasePreviewTransfer();
        m_Error = "BGFX could not queue the preview transfer.";
        return false;
    }
    m_TransferBounds = surface->bounds;
    gfx::Frame(); // submit pending GPU work so standalone callers can poll it
    return true;
}

std::optional<CompositePreview> Compositor::PollAsyncPreview() {
    if (!AsyncPreviewPending()) return {};
    if (gfx::LastFrame() < m_ReadyFrame) gfx::Frame();
    if (gfx::LastFrame() < m_ReadyFrame) return {};
    m_ReadyFrame = UINT32_MAX;
    const bool discard = m_DiscardPreview;
    CompositePreview result{m_TransferBounds.w, m_TransferBounds.h, std::move(m_Readback)};
    ReleasePreviewTransfer();
    m_Error = {};
    if (discard) return {};
    return result;
}

HistogramBins Compositor::Histogram(const LayerStack& stack) {
    return HistogramRgb(stack).luminance;
}

CompositeHistogram Compositor::HistogramRgb(const LayerStack& stack) {
    const auto preview = ReadPreview(stack, 512);
    CompositeHistogram bins;
    for (std::size_t i = 0; i < preview.pixels.size(); i += 4) {
        const auto* pixel = preview.pixels.data() + i;
        if (!pixel[3]) continue;
        const int luma = (54 * pixel[0] + 183 * pixel[1] + 19 * pixel[2] + 128) / 256;
        ++bins.luminance[luma];
        ++bins.red[pixel[0]];
        ++bins.green[pixel[1]];
        ++bins.blue[pixel[2]];
    }
    return bins;
}

bool WriteCompositeFile(CompositePreview preview, int ppi, const std::filesystem::path& path,
                        std::string& error, bool replace, const TransferCallback& callback) {
    try {
        CheckTransfer(callback, 35);
        Image image(preview.width, preview.height, std::move(preview.pixels));
        StagedFile staging(path);
        CheckTransfer(callback, 50);
        if (!image.SaveToFile(PathText(staging.Temporary()), ppi)) {
            error = "Could not export. Check the path and image extension.";
            return false;
        }
        CheckTransfer(callback, 98, true);
        staging.Publish(replace);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Compositor::Export(const LayerStack& stack, const std::filesystem::path& path, bool replace) {
    const auto bounds = stack.CanvasBounds();
    auto rendered = ReadPreview(stack, std::max(bounds.w, bounds.h));
    if (rendered.pixels.empty()) return false;
    std::string error;
    return WriteCompositeFile(std::move(rendered), stack.ResolutionPpi(), path, error, replace);
}

bool Compositor::Merge(Document& document, bool visible) {
    auto& stack = document.layers;
    auto plan = PlanGroupRender(stack, visible ? GroupRenderAction::MergeVisible : GroupRenderAction::MergeDown);
    if (!plan) return false;
    const auto anchor = plan.roots.front();
    Bytes pixels;
    if (visible) pixels = ReadPixels(stack);
    else {
        Invalidate();
        pixels = ReadRendered(Compose(stack, stack.Index(anchor), stack.Index(plan.roots.back()) + 1,
            nullptr, plan.output.parent), stack.Width(), stack.Height());
    }
    if (!stack.ReplaceRendered(plan.sources, anchor, std::move(plan.output), std::move(pixels))) return false;
    commands::Commit(document, visible ? "Merge visible" : "Merge down");
    return true;
}

bool Compositor::RasterizeGroup(Document& document, std::uint64_t id) {
    auto& stack = document.layers;
    auto plan = PlanGroupRender(stack, GroupRenderAction::Rasterize, id);
    if (!plan) return false;
    id = plan.roots.front();
    Invalidate();
    auto pixels = ReadRendered(Compose(stack, 0, stack.Count(), nullptr, 0, stack.Find(id)), stack.Width(), stack.Height());
    if (!stack.ReplaceRendered(plan.sources, id, std::move(plan.output), std::move(pixels))) return false;
    commands::Commit(document, "Rasterize group");
    return true;
}

CompositePreview Compositor::PreviewUngroup(const Document& document, std::uint64_t id, int maxSide) {
    const auto& live = document.layers;
    if (ValidateUngroup(live, id, true) != GroupOperationError::None) return {};
    LayerStack stage(live.Width(), live.Height());
    stage.Restore(live.Capture());
    if (!stage.Ungroup(id)) return {};
    struct ClearStageCache {
        Compositor& renderer;
        ~ClearStageCache() { renderer.Invalidate(); }
    } clear{*this};
    return ReadPreview(stage, maxSide);
}

} // namespace core
