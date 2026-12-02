#include "core/Compositor.h"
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
layout(location=4) uniform ivec2 offset;
layout(location=5) uniform vec2 tone;
layout(location=6) uniform vec3 levels;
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

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 dst = texelFetch(below, p, 0);
    ivec2 local = p - offset;
    if (any(lessThan(local, ivec2(0))) || any(greaterThanEqual(local, textureSize(below, 0)))) {
        result = dst;
        return;
    }
    float amount = opacity * (masked ? texelFetch(maskImage, local, 0).r : 1.0);
    if (layerKind != 0) {
        vec3 revised = layerKind == 2
            ? pow(clamp((dst.rgb - levels.x) / (levels.y - levels.x), 0.0, 1.0), vec3(1.0 / levels.z))
            : clamp((dst.rgb - 0.5) * exp2(tone.y * 2.0) + 0.5 + tone.x, 0.0, 1.0);
        result = dst.a > 0.0 ? vec4(mix(dst.rgb, revised, amount), dst.a) : dst;
        return;
    }
    vec4 src = texelFetch(content, local, 0);
    float alpha = src.a * amount;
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

bool Compositor::EnsureTargets(int width, int height) {
    if (m_Width == width && m_Height == height) return true;
    m_Width = 0;
    m_Height = 0;
    for (int i = 0; i < 2; ++i) {
        m_Targets[i].Create(GL_TEXTURE_2D);
        m_Targets[i].AllocateStorage2D(1, GL_RGBA8, width, height);
        m_Targets[i].SetParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_Targets[i].SetParameteri(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        m_Targets[i].SetParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_Targets[i].SetParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_Framebuffers[i].Create();
        m_Framebuffers[i].AttachTexture(GL_COLOR_ATTACHMENT0, m_Targets[i], 0);
        if (!m_Framebuffers[i].CheckStatus(GL_FRAMEBUFFER)) return false;
    }
    m_Width = width;
    m_Height = height;
    return true;
}

GLuint Compositor::Compose(const LayerStack& stack, int first, int last) {
    if (!m_Program || !EnsureTargets(stack.Width(), stack.Height())) return 0;
    DrawState state;
    glViewport(0, 0, m_Width, m_Height);
    glUseProgram(m_Program);
    m_Vao.Bind();
    const GLfloat transparent[4]{};
    glClearNamedFramebufferfv(m_Framebuffers[0].GetId(), GL_COLOR, 0, transparent);
    int front = 0;
    for (int i = first; i < last; ++i) {
        const auto* layer = stack.At(i);
        const auto& props = layer->props;
        if (!props.visible || props.opacity <= 0) continue;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_Framebuffers[1 - front].GetId());
        glBindTextureUnit(0, m_Targets[front].GetId());
        glBindTextureUnit(1, layer->image ? layer->image->Texture() : 0);
        glBindTextureUnit(2, layer->mask ? layer->mask->Texture() : 0);
        glUniform1f(0, props.opacity);
        glUniform1i(1, static_cast<int>(props.blend));
        glUniform1i(2, static_cast<int>(props.kind));
        glUniform1i(3, !!layer->mask);
        glUniform2i(4, props.x, props.y);
        glUniform2f(5, props.brightness, props.contrast);
        glUniform3f(6, props.blackPoint, props.whitePoint, props.gamma);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        front = 1 - front;
    }
    return m_Targets[front].GetId();
}

GLuint Compositor::Render(const LayerStack& stack) {
    if (m_LastStack == &stack && m_LastRevision == stack.Revision()) return m_Rendered;
    m_Rendered = Compose(stack, 0, stack.Count());
    if (m_Rendered) {
        m_LastStack = &stack;
        m_LastRevision = stack.Revision();
    }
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
    if (!texture) return {};
    Bytes pixels(std::size_t(stack.Width()) * stack.Height() * 4);
    ReadbackState state;
    glGetTextureImage(texture, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixels.size()), pixels.data());
    return pixels;
}

bool Compositor::Export(const LayerStack& stack, const std::filesystem::path& path, bool replace) {
    const auto pixels = ReadPixels(stack);
    if (pixels.empty()) return false;
    Image image(stack.Width(), stack.Height());
    std::copy(pixels.begin(), pixels.end(), image.GetPixels());
    StagedFile staging(path);
    if (!image.SaveToFile(PathText(staging.Temporary()))) return false;
    staging.Publish(replace);
    return true;
}

bool Compositor::Merge(Document& document, bool visible) {
    auto& stack = document.layers;
    if (visible ? !commands::CanMergeVisible(document) : !commands::CanMergeDown(document)) return false;
    const int upper = stack.SelectedIndex();
    auto pixels = visible ? ReadPixels(stack) : ReadPixels(stack, upper - 1, upper + 1);
    if (pixels.empty()) return false;
    int position = upper - 1;
    std::string name = visible ? "Merged visible" : stack.At(position)->props.name;
    if (visible) {
        position = 0;
        for (int index = stack.Count() - 1; index >= 0; --index) {
            if (stack.At(index)->props.visible) stack.Remove(index, true);
        }
    } else {
        stack.Remove(upper, true);
        stack.Remove(position, true);
    }
    stack.Insert(position, {std::move(name)}, std::move(pixels));
    commands::Commit(document, visible ? "Merge visible" : "Merge down");
    return true;
}

} // namespace core
