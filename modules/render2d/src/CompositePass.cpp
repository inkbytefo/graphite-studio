#include "CompositePass.h"
#include "gfx/Device.h"

namespace render2d {
using core::Rect;
using core::LayerProperties;
using core::IdentityToneCurve;
using core::MaxCurvePoints;
using core::LayerKind;

namespace {
constexpr std::uint32_t Point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
constexpr std::uint32_t Linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
bgfx::ViewId Target(const gfx::Surface& surface, int width, int height) {
    const auto view = gfx::NextView();
    bgfx::setViewFrameBuffer(view, surface.Target());
    bgfx::setViewRect(view, 0, 0, width, height);
    return view;
}
}

bool CompositePass::Init() {
    constexpr std::array names{"s_below", "s_content", "s_mask",
        "u_layer", "u_tile", "u_canvas", "u_inverseX", "u_inverseY", "u_tone", "u_levels",
        "u_channelWeights", "u_curveCounts", "u_curves", "s_preview", "u_previewUv"};
    static_assert(names.size() == Count);
    for (std::size_t i = 0; i < Count; ++i) {
        const auto type = i <= Mask || i == Preview ? bgfx::UniformType::Sampler : bgfx::UniformType::Vec4;
        m_Uniforms[i] = bgfx::createUniform(names[i], type, i == Curves ? 64 : 1);
    }
    m_Initialized = true;
    m_Composite = gfx::Program("composite");
    m_Scale = gfx::Program("preview");
    m_Triangle = gfx::CreateFullscreenTriangle();
    const std::uint32_t zero = 0;
    return bgfx::isValid(m_Composite) && bgfx::isValid(m_Scale) && bgfx::isValid(m_Triangle) &&
        m_Transparent.Create(1, 1) && m_Transparent.Upload(0, 0, 1, 1, &zero, 4);
}

CompositePass::~CompositePass() {
    if (m_Initialized) for (const auto handle : m_Uniforms)
        if (bgfx::isValid(handle)) bgfx::destroy(handle);
    for (const auto handle : {m_Composite, m_Scale})
        if (bgfx::isValid(handle)) bgfx::destroy(handle);
    if (bgfx::isValid(m_Triangle)) bgfx::destroy(m_Triangle);
}

void CompositePass::Clear(const gfx::Surface& out, int width, int height) {
    const auto view = Target(out, width, height);
    bgfx::setViewClear(view, BGFX_CLEAR_COLOR, 0);
    bgfx::touch(view);
}

void CompositePass::Draw(const gfx::Surface& out, gfx::TextureView below, gfx::TextureView content,
                         gfx::TextureView mask, const LayerProperties& props, Rect tile,
                         int canvasW, int canvasH, bool preserveAlpha, bool tiledContent) {
    using Vec = std::array<float, 4>;
    const auto set = [&](Uniform uniform, Vec value) { bgfx::setUniform(m_Uniforms[uniform], value.data()); };
    const auto bind = [&](unsigned slot, Uniform sampler, gfx::TextureView texture) {
        bgfx::setTexture(slot, m_Uniforms[sampler], (texture ? texture : m_Transparent.View()).handle, Point);
    };
    const auto view = Target(out, tile.w, tile.h);
    bgfx::setVertexBuffer(0, m_Triangle);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bind(0, Below, below);
    bind(1, Content, content);
    bind(2, Mask, mask);
    const auto kind = (props.kind == LayerKind::Group || props.kind == LayerKind::Vector) ? LayerKind::Raster : props.kind;
    static_assert(static_cast<int>(LayerKind::HueSaturation) == 6 && MaxCurvePoints == 16);
    set(Layer, {props.opacity, float(props.blend), float(kind), mask ? 1.f : 0.f});
    set(Tile, {float(tile.x), float(tile.y), float(tile.w), float(tile.h)});
    set(Canvas, {float(canvasW), float(canvasH), preserveAlpha ? 1.f : 0.f, tiledContent ? 1.f : 0.f});
    const auto inverse = CanvasToLayer(props.x, props.y, props.affine);
    set(InverseX, {inverse.x[0], inverse.x[1], inverse.x[2], 0});
    set(InverseY, {inverse.y[0], inverse.y[1], inverse.y[2], 0});
    set(Tone, {props.brightness, props.contrast, props.hue, props.saturation});
    set(Levels, {props.blackPoint, props.whitePoint, props.gamma, 0});
    set(Mix, {props.mix[0], props.mix[1], props.mix[2], 0});
    if (kind == LayerKind::Curves) {
        Vec counts{};
        std::array<Vec, 64> points{};
        for (int channel = 0; channel < 4; ++channel) {
            const auto& values = channel ? props.channelCurves[channel - 1] : props.curve;
            if (values == IdentityToneCurve) continue;
            counts[channel] = float(values.size());
            for (std::size_t i = 0; i < values.size() && i < MaxCurvePoints; ++i)
                points[channel * MaxCurvePoints + i] = {values[i][0], values[i][1], 0, 0};
        }
        set(Counts, counts);
        bgfx::setUniform(m_Uniforms[Curves], points.data(), points.size());
    }
    bgfx::submit(view, m_Composite);
}

void CompositePass::Scale(const gfx::Surface& out, gfx::TextureView input, Rect bounds, int sourceW, int sourceH,
                          int outW, int outH, gfx::Sampling sampling) {
    const auto view = Target(out, outW, outH);
    bgfx::setVertexBuffer(0, m_Triangle);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    const float uv[]{float(bounds.x) / sourceW, float(bounds.y) / sourceH,
                     float(bounds.w) / sourceW, float(bounds.h) / sourceH};
    bgfx::setUniform(m_Uniforms[PreviewUv], uv);
    bgfx::setTexture(0, m_Uniforms[Preview], input.handle, sampling == gfx::Sampling::Linear ? Linear : Point);
    bgfx::submit(view, m_Scale);
}
}
