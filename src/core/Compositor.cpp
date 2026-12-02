#include "core/Compositor.h"
#include "core/GroupOperations.h"
#include "core/DocumentCommands.h"
#include "core/Image.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <iostream>

namespace core {
namespace {
constexpr const char* Vertex = R"GLSL(
#version 450 core
void main() {
    vec2 vertices[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    gl_Position = vec4(vertices[gl_VertexID], 0.0, 1.0);
}
)GLSL";

constexpr const char* Fragment = R"GLSL(
#version 450 core
layout(binding=0) uniform sampler2D below;
layout(binding=1) uniform sampler2D content;
layout(binding=2) uniform sampler2D maskImage;
layout(location=0) uniform float opacity;
layout(location=1) uniform int blendMode;
layout(location=2) uniform int layerKind;
layout(location=3) uniform bool masked;
layout(location=4) uniform vec3 inverseX;
layout(location=5) uniform vec2 tone;
layout(location=6) uniform vec3 levels;
layout(location=7) uniform vec3 channelWeights;
layout(location=8) uniform ivec4 curveCounts;
layout(location=27) uniform vec2 curves[64];
layout(location=91) uniform vec2 hueSaturation;
layout(location=25) uniform bool preserveAlpha;
layout(location=26) uniform vec3 inverseY;
layout(location=92) uniform ivec2 tileOrigin;
layout(location=93) uniform ivec2 canvasSize;
layout(location=94) uniform bool tiledContent;
out vec4 result;

vec3 blend(vec3 dst, vec3 src) {
    switch (blendMode) {
        case 1: return src * dst;
        case 2: return src + dst - src * dst;
        case 3: return mix(2.0 * dst * src, 1.0 - 2.0 * (1.0 - dst) * (1.0 - src),
                           greaterThanEqual(dst, vec3(0.5)));
        case 4: {
            vec3 d = mix(((16.0 * dst - 12.0) * dst + 4.0) * dst, sqrt(dst),
                         greaterThan(dst, vec3(0.25)));
            return mix(dst - (1.0 - 2.0 * src) * dst * (1.0 - dst),
                       dst + (2.0 * src - 1.0) * (d - dst), greaterThan(src, vec3(0.5)));
        }
        case 5: return abs(dst - src);
        default: return src;
    }
}

float curveValue(float value, int channel) {
    int start = channel * 16;
    int count = curveCounts[channel];
    if (count == 0) return value;
    for (int i = 1; i < count; ++i) {
        vec2 b = curves[start + i];
        if (value > b.x) continue;
        vec2 a = curves[start + i - 1];
        return mix(a.y, b.y, (value - a.x) / (b.x - a.x));
    }
    return curves[start + count - 1].y;
}

vec3 applyHueSaturation(vec3 rgb) {
    if (hueSaturation == vec2(0.0)) return rgb;
    float hi = max(max(rgb.r, rgb.g), rgb.b);
    float lo = min(min(rgb.r, rgb.g), rgb.b);
    float chroma = hi - lo;
    if (chroma <= 0.0) return rgb;
    float l = (hi + lo) * 0.5;
    float capacity = 1.0 - abs(2.0 * l - 1.0);
    float saturation = clamp(chroma / capacity * (1.0 + hueSaturation.y), 0.0, 1.0);
    float h;
    if (hi == rgb.r) h = (rgb.g - rgb.b) / chroma;
    else if (hi == rgb.g) h = (rgb.b - rgb.r) / chroma + 2.0;
    else h = (rgb.r - rgb.g) / chroma + 4.0;
    h += hueSaturation.x / 60.0;
    vec3 ramp = clamp(abs(mod(h + vec3(0.0, 4.0, 2.0), 6.0) - 3.0) - 1.0, 0.0, 1.0);
    return l + capacity * saturation * (ramp - 0.5);
}

vec3 adjust(vec3 color) {
    if (layerKind == 2)
        return pow(clamp((color - levels.x) / (levels.y - levels.x), 0.0, 1.0), vec3(1.0 / levels.z));
    if (layerKind == 3) return vec3(
        curveValue(curveValue(color.r, 0), 1),
        curveValue(curveValue(color.g, 0), 2),
        curveValue(curveValue(color.b, 0), 3));
    if (layerKind == 4) return vec3(dot(color, channelWeights) / dot(channelWeights, vec3(1.0)));
    if (layerKind == 6) return applyHueSaturation(color);
    return clamp((color - 0.5) * exp2(tone.y * 2.0) + 0.5 + tone.x, 0.0, 1.0);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 dst = texelFetch(below, p, 0);
    vec3 point = vec3(gl_FragCoord.xy + vec2(tileOrigin), 1.0);
    ivec2 local = ivec2(floor(vec2(dot(inverseX, point), dot(inverseY, point))));
    if (any(lessThan(local, ivec2(0))) || any(greaterThanEqual(local, canvasSize))) {
        result = dst;
        return;
    }
    float amount = opacity * (masked ? texelFetch(maskImage, local, 0).r : 1.0);
    if (layerKind != 0) {
        result = dst.a > 0.0 ? vec4(mix(dst.rgb, adjust(dst.rgb), amount), dst.a) : dst;
        return;
    }
    // Only isolated group/clipping content is tile-local. Layer masks and
    // transformed raster texels always use the full source coordinate space.
    vec4 src = texelFetch(content, tiledContent ? p : local, 0);
    float alpha = src.a * amount;
    if (preserveAlpha) {
        result = dst.a > 0.0 ? vec4(mix(dst.rgb, blend(dst.rgb, src.rgb), alpha), dst.a) : dst;
        return;
    }
    float combined = alpha + dst.a * (1.0 - alpha);
    vec3 rgb = alpha * mix(src.rgb, blend(dst.rgb, src.rgb), dst.a) + dst.rgb * dst.a * (1.0 - alpha);
    result = combined > 0.0 ? vec4(rgb / combined, combined) : vec4(0.0);
}
)GLSL";

GLuint Compile(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char error[2048]{};
    glGetShaderInfoLog(shader, sizeof(error), nullptr, error);
    std::cerr << "Compositor shader: " << error << '\n';
    glDeleteShader(shader);
    return 0;
}

class DrawState {
public:
    DrawState() {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_POLYGON_MODE, polygon);
        glGetBooleanv(GL_COLOR_WRITEMASK, color);
        for (GLuint unit = 0; unit < 3; ++unit) {
            glGetIntegeri_v(GL_TEXTURE_BINDING_2D, unit, &textures[unit]);
            glGetIntegeri_v(GL_SAMPLER_BINDING, unit, &samplers[unit]);
            glBindSampler(unit, 0);
        }
        for (int i = 0; i < CapabilityCount; ++i) {
            enabled[i] = glIsEnabled(capabilities[i]);
            glDisable(capabilities[i]);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

    ~DrawState() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glUseProgram(program);
        glBindVertexArray(vao);
        for (GLuint unit = 0; unit < 3; ++unit) {
            glBindTextureUnit(unit, textures[unit]);
            glBindSampler(unit, samplers[unit]);
        }
        for (int i = 0; i < CapabilityCount; ++i)
            if (enabled[i]) glEnable(capabilities[i]);
        glColorMask(color[0], color[1], color[2], color[3]);
        glPolygonMode(GL_FRONT_AND_BACK, polygon[0]);
    }

private:
    static constexpr GLenum capabilities[] = {
        GL_BLEND, GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_CULL_FACE, GL_STENCIL_TEST, GL_FRAMEBUFFER_SRGB, GL_DITHER
    };
    static constexpr int CapabilityCount = sizeof(capabilities) / sizeof(capabilities[0]);
    GLint framebuffer, viewport[4], program, vao, polygon[2], textures[3], samplers[3];
    GLboolean enabled[CapabilityCount], color[4];
};
} // namespace

Compositor::~Compositor() {
    ReleasePreviewTransfer();
    if (m_Program) glDeleteProgram(m_Program);
}

bool Compositor::Init() {
    const auto vertex = Compile(GL_VERTEX_SHADER, Vertex);
    const auto fragment = Compile(GL_FRAGMENT_SHADER, Fragment);
    if (vertex && fragment) {
        m_Program = glCreateProgram();
        glAttachShader(m_Program, vertex);
        glAttachShader(m_Program, fragment);
        glLinkProgram(m_Program);
    }
    if (vertex) glDeleteShader(vertex);
    if (fragment) glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    if (m_Program) glGetProgramiv(m_Program, GL_LINK_STATUS, &linked);
    if (linked) m_Vao.Create();
    return linked == GL_TRUE;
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
    m_PreviewFramebuffer.Destroy();
    m_PreviewTarget.Destroy();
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
        for (int i = 0; i < 2; ++i) {
            auto& target = surface.targets[i];
            auto& framebuffer = surface.framebuffers[i];
            target.Create(GL_TEXTURE_2D);
            target.AllocateStorage2D(1, GL_RGBA8, width, height);
            target.SetParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            target.SetParameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            target.SetParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            target.SetParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            framebuffer.Create();
            framebuffer.AttachTexture(GL_COLOR_ATTACHMENT0, target, 0);
            if (!framebuffer.CheckStatus(GL_FRAMEBUFFER)) {
                m_Error = "OpenGL could not allocate a compositor surface.";
                surface = {};
                return false;
            }
        }
        surface.width = width;
        surface.height = height;
    }
    surface.front = 0;
    const GLfloat transparent[4]{};
    glClearNamedFramebufferfv(surface.framebuffers[0].GetId(), GL_COLOR, 0, transparent);
    return true;
}

void Compositor::Draw(Surface& surface, const LayerProperties& props, GLuint content, GLuint mask,
                      bool preserveAlpha, bool tiledContent) {
    const int back = 1 - surface.front;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surface.framebuffers[back].GetId());
    glBindTextureUnit(0, surface.targets[surface.front].GetId());
    glBindTextureUnit(1, content);
    glBindTextureUnit(2, mask);
    glUniform1f(0, props.opacity);
    glUniform1i(1, static_cast<int>(props.blend));
    const auto kind = props.kind == LayerKind::Group ? LayerKind::Raster : props.kind;
    glUniform1i(2, static_cast<int>(kind));
    glUniform1i(3, mask != 0);
    const auto inverse = CanvasToLayer(props.x, props.y, props.affine);
    glUniform3fv(4, 1, inverse.x.data());
    glUniform3fv(26, 1, inverse.y.data());
    glUniform2f(5, props.brightness, props.contrast);
    if (kind == LayerKind::Levels) glUniform3f(6, props.blackPoint, props.whitePoint, props.gamma);
    if (kind == LayerKind::BlackWhite) glUniform3fv(7, 1, props.mix.data());
    static_assert(static_cast<int>(LayerKind::HueSaturation) == 6);
    if (kind == LayerKind::Curves) {
        static_assert(sizeof(CurvePoint) == sizeof(GLfloat) * 2);
        static_assert(MaxCurvePoints == 16);
        std::array<GLint, 4> counts{};
        for (int channel = 0; channel < 4; ++channel) {
            const auto& points = channel == 0 ? props.curve : props.channelCurves[channel - 1];
            if (points == IdentityToneCurve) continue;
            counts[channel] = static_cast<GLint>(points.size());
            glUniform2fv(27 + channel * MaxCurvePoints, counts[channel], points.front().data());
        }
        glUniform4iv(8, 1, counts.data());
    }
    if (kind == LayerKind::HueSaturation) glUniform2f(91, props.hue, props.saturation);
    glUniform1i(25, preserveAlpha);
    glUniform1i(94, tiledContent);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    surface.front = back;
}

bool Compositor::DrawLayer(const LayerStack& stack, const ChildLists& children, const Layer& layer,
                           int depth, bool preserveAlpha, const LayerTransformPreview* preview, bool isolateBase) {
    if (!layer.props.visible || layer.props.opacity <= 0 || (layer.image && !layer.image->HasCoverage()) ||
        (layer.mask && !layer.mask->HasCoverage())) return true;
    GLuint content = layer.image ? layer.image->Texture() : 0;
    if (layer.props.kind == LayerKind::Group) {
        if (!DrawChildren(stack, children, layer.id, depth + 1, 0, stack.Count(), preview)) return false;
        const auto& group = m_Surfaces[depth + 1];
        content = group.targets[group.front].GetId();
    }
    auto props = layer.props;
    if (preview && preview->layer == layer.id && layer.image) {
        props.x = preview->x;
        props.y = preview->y;
        props.affine = preview->affine;
    }
    if (isolateBase) props.blend = BlendMode::Normal;
    Draw(m_Surfaces[depth], props, content, layer.mask ? layer.mask->Texture() : 0,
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
        Draw(surface, composite, clipping.targets[clipping.front].GetId(), 0, false, true);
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
    m_Stitched.texture.Create(GL_TEXTURE_2D);
    m_Stitched.texture.AllocateStorage2D(1, GL_RGBA8, width, height);
    m_Stitched.texture.SetParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    m_Stitched.texture.SetParameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    m_Stitched.texture.SetParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    m_Stitched.texture.SetParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    m_Stitched.framebuffer.Create();
    m_Stitched.framebuffer.AttachTexture(GL_COLOR_ATTACHMENT0, m_Stitched.texture, 0);
    if (!m_Stitched.framebuffer.CheckStatus(GL_FRAMEBUFFER)) {
        m_Stitched = {};
        m_Error = "OpenGL could not allocate the compositor output texture.";
        return false;
    }
    m_Stitched.width = width;
    m_Stitched.height = height;
    return true;
}

GLuint Compositor::Compose(const LayerStack& stack, int first, int last, const LayerTransformPreview* preview,
                          std::uint64_t parent, const Layer* isolated) {
    m_Error = {};
    if (!m_Program) {
        m_Error = "The OpenGL compositor is not available.";
        return 0;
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
    else if (!PrepareStitchedOutput(width, height)) return 0;

    // Reuse the same stable sibling order across tiles instead of rescanning
    // the flat layer stack for each group on every tile.
    ChildLists children;
    for (int i = 0; i < stack.Count(); ++i) children[stack.At(i)->props.parent].push_back(i);
    DrawState state;
    glUseProgram(m_Program);
    m_Vao.Bind();
    glUniform2i(93, width, height);
    m_UsedSurfaces = 0;
    auto& root = m_Surfaces[0];
    for (int y = 0; y < height; y += tileHeight) {
        for (int x = 0; x < width; x += tileWidth) {
            const int spanX = std::min(tileWidth, width - x), spanY = std::min(tileHeight, height - y);
            glUniform2i(92, x, y);
            glViewport(0, 0, spanX, spanY);
            const bool drawn = isolated
                ? BeginSurface(0) && DrawLayer(stack, children, *isolated, 0, false, preview, true)
                : DrawChildren(stack, children, parent, 0, first, last, preview);
            if (!drawn) {
                if (m_Error.empty()) m_Error = "The layer tree exceeds the compositor surface limit.";
                return 0;
            }
            if (stitch)
                glCopyImageSubData(root.targets[root.front].GetId(), GL_TEXTURE_2D, 0, 0, 0, 0,
                    m_Stitched.texture.GetId(), GL_TEXTURE_2D, 0, x, y, 0, spanX, spanY, 1);
        }
    }
    for (auto i = m_UsedSurfaces; i < static_cast<int>(m_Surfaces.size()); ++i) m_Surfaces[i] = {};
    return stitch ? m_Stitched.texture.GetId() : root.targets[root.front].GetId();
}

GLuint Compositor::Render(const LayerStack& stack, const LayerTransformPreview* preview) {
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

namespace {
class ReadbackState {
public:
    ReadbackState() {
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_PACK_ROW_LENGTH, &rowLength);
        glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
        glGetIntegerv(GL_PACK_SKIP_PIXELS, &skipPixels);
        glGetIntegerv(GL_PACK_SKIP_ROWS, &skipRows);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    }
    ~ReadbackState() {
        glPixelStorei(GL_PACK_ROW_LENGTH, rowLength);
        glPixelStorei(GL_PACK_ALIGNMENT, alignment);
        glPixelStorei(GL_PACK_SKIP_PIXELS, skipPixels);
        glPixelStorei(GL_PACK_SKIP_ROWS, skipRows);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    }
private:
    GLint buffer, rowLength, alignment, skipPixels, skipRows;
};
}

std::optional<std::array<unsigned char, 4>> Compositor::Sample(const LayerStack& stack, int x, int y) {
    if (x < 0 || y < 0 || x >= stack.Width() || y >= stack.Height()) return {};
    const auto texture = Render(stack);
    if (!texture) return {};
    ReadbackState state;
    std::array<unsigned char, 4> pixel{};
    glGetTextureSubImage(texture, 0, x, y, 0, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.size(), pixel.data());
    return pixel;
}

Bytes Compositor::ReadPixels(const LayerStack& stack, int first, int last) {
    const GLuint texture = last < 0 ? Render(stack) : Compose(stack, first, last);
    if (last >= 0) Invalidate();
    return ReadTexture(texture, stack);
}

Bytes Compositor::ReadTexture(GLuint texture, const LayerStack& stack) {
    if (!texture) return {};
    Bytes pixels(std::size_t(stack.Width()) * stack.Height() * 4);
    ReadbackState state;
    glGetTextureImage(texture, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixels.size()), pixels.data());
    return pixels;
}

std::optional<Compositor::PreviewSurface> Compositor::PreparePreview(const LayerStack& stack, int maxSide, PreviewFilter filter) {
    if (maxSide <= 0) {
        m_Error = "Preview size must be positive.";
        return {};
    }
    const auto [left, top, width, height] = stack.CanvasBounds();
    const double scale = std::min(1.0, double(maxSide) / std::max(width, height));
    const auto source = Render(stack);
    if (!source) return {};
    if (scale == 1.0) return PreviewSurface{source, {left, top, width, height}};
    const int smallWidth = std::max(1, int(width * scale));
    const int smallHeight = std::max(1, int(height * scale));
    if (smallWidth != m_PreviewWidth || smallHeight != m_PreviewHeight) {
        ReleasePreview();
        if (!CanAllocateScratch(std::size_t(smallWidth) * smallHeight * 4)) {
            m_Error = "GPU scratch memory limit reached while preparing the image preview.";
            return {};
        }
        m_PreviewTarget.Create(GL_TEXTURE_2D);
        m_PreviewTarget.AllocateStorage2D(1, GL_RGBA8, smallWidth, smallHeight);
        m_PreviewFramebuffer.Create();
        m_PreviewFramebuffer.AttachTexture(GL_COLOR_ATTACHMENT0, m_PreviewTarget, 0);
        if (!m_PreviewFramebuffer.CheckStatus(GL_FRAMEBUFFER)) {
            ReleasePreview();
            m_Error = "OpenGL could not allocate a preview surface.";
            return {};
        }
        m_PreviewWidth = smallWidth;
        m_PreviewHeight = smallHeight;
    }
    const auto& root = m_Surfaces[0];
    const auto framebuffer = m_Stitched.texture.GetId() == source ? m_Stitched.framebuffer.GetId()
        : root.framebuffers[source == root.targets[0].GetId() ? 0 : 1].GetId();
    const auto scissor = glIsEnabled(GL_SCISSOR_TEST);
    const auto srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBlitNamedFramebuffer(framebuffer, m_PreviewFramebuffer.GetId(),
        left, top, left + width, top + height,
        0, 0, smallWidth, smallHeight, GL_COLOR_BUFFER_BIT, filter == PreviewFilter::Linear ? GL_LINEAR : GL_NEAREST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (srgb) glEnable(GL_FRAMEBUFFER_SRGB);
    return PreviewSurface{m_PreviewTarget.GetId(), {0, 0, smallWidth, smallHeight}};
}

CompositePreview Compositor::ReadPreview(const LayerStack& stack, int maxSide, PreviewFilter filter) {
    const auto surface = PreparePreview(stack, maxSide, filter);
    if (!surface) return {};
    const auto [x, y, w, h] = surface->bounds;
    Bytes pixels(std::size_t(w) * h * 4);
    ReadbackState state;
    glGetTextureSubImage(surface->texture, 0, x, y, 0, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE,
        static_cast<GLsizei>(pixels.size()), pixels.data());
    return {w, h, std::move(pixels)};
}

void Compositor::ReleasePreviewTransfer() {
    if (m_PreviewFence) glDeleteSync(m_PreviewFence);
    m_PreviewFence = nullptr;
    m_PreviewTransfer.Destroy();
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
    const auto bytes = std::size_t(w) * h * 4;
    if (!CanAllocateScratch(bytes)) {
        m_Error = "GPU scratch memory limit reached while preparing the preview transfer.";
        return false;
    }
    m_PreviewTransfer.Create();
    m_PreviewTransfer.AllocateStorage(static_cast<GLsizeiptr>(bytes), nullptr, GL_MAP_READ_BIT);
    GLint64 actual = 0;
    glGetNamedBufferParameteri64v(m_PreviewTransfer.GetId(), GL_BUFFER_SIZE, &actual);
    if (actual != static_cast<GLint64>(bytes)) {
        ReleasePreviewTransfer();
        m_Error = "OpenGL could not allocate the preview transfer buffer.";
        return false;
    }
    ReadbackState state;
    m_PreviewTransfer.Bind(GL_PIXEL_PACK_BUFFER);
    glGetTextureSubImage(surface->texture, 0, x, y, 0, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE,
        static_cast<GLsizei>(bytes), nullptr);
    m_PreviewFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!m_PreviewFence) {
        ReleasePreviewTransfer();
        m_Error = "OpenGL could not track the preview transfer.";
        return false;
    }
    m_TransferBounds = surface->bounds;
    glFlush();
    return true;
}

std::optional<CompositePreview> Compositor::PollAsyncPreview() {
    if (!m_PreviewFence) return {};
    const auto status = glClientWaitSync(m_PreviewFence, 0, 0);
    if (status == GL_TIMEOUT_EXPIRED) return {};
    if (status == GL_WAIT_FAILED) {
        ReleasePreviewTransfer();
        m_Error = "OpenGL preview transfer failed.";
        return {};
    }
    if (m_DiscardPreview) {
        ReleasePreviewTransfer();
        m_Error = {};
        return {};
    }
    const auto [x, y, w, h] = m_TransferBounds;
    CompositePreview result{w, h, {}};
    try {
        result.pixels.resize(std::size_t(w) * h * 4);
    } catch (const std::exception&) {
        ReleasePreviewTransfer();
        m_Error = "Could not allocate CPU memory for the OpenGL preview.";
        return {};
    }
    const auto buffer = m_PreviewTransfer.GetId();
    const auto* data = static_cast<const unsigned char*>(
        glMapNamedBufferRange(buffer, 0, static_cast<GLsizeiptr>(result.pixels.size()), GL_MAP_READ_BIT));
    if (data) std::copy_n(data, result.pixels.size(), result.pixels.begin());
    const auto valid = data && glUnmapNamedBuffer(buffer);
    ReleasePreviewTransfer();
    m_Error = valid ? "" : "OpenGL preview data could not be mapped.";
    if (!valid) return {};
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
        pixels = ReadTexture(Compose(stack, stack.Index(anchor), stack.Index(plan.roots.back()) + 1,
            nullptr, plan.output.parent), stack);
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
    auto pixels = ReadTexture(Compose(stack, 0, stack.Count(), nullptr, 0, stack.Find(id)), stack);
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
