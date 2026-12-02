$input v_texcoord0
#include <bgfx_shader.sh>

SAMPLER2D(s_below, 0);
SAMPLER2D(s_content, 1);
SAMPLER2D(s_mask, 2);
uniform vec4 u_layer; // opacity, blend, layer kind, mask enabled
uniform vec4 u_tile;  // canvas origin and physical tile size
uniform vec4 u_canvas; // canvas extent, preserve alpha, tile-local content
uniform vec4 u_inverseX;
uniform vec4 u_inverseY;
uniform vec4 u_tone;
uniform vec4 u_levels;
uniform vec4 u_channelWeights;
uniform vec4 u_curveCounts;
uniform vec4 u_curves[64];

vec3 blend(vec3 dst, vec3 src) {
    switch (int(u_layer.y)) {
        case 1: return src * dst;
        case 2: return src + dst - src * dst;
        case 3: return mix(2.0 * dst * src, 1.0 - 2.0 * (1.0 - dst) * (1.0 - src),
                           greaterThanEqual(dst, vec3_splat(0.5)));
        case 4: {
            vec3 d = mix(((16.0 * dst - 12.0) * dst + 4.0) * dst, sqrt(dst),
                         greaterThan(dst, vec3_splat(0.25)));
            return mix(dst - (1.0 - 2.0 * src) * dst * (1.0 - dst),
                       dst + (2.0 * src - 1.0) * (d - dst), greaterThan(src, vec3_splat(0.5)));
        }
        case 5: return abs(dst - src);
        default: return src;
    }
}

float curveValue(float value, int channel) {
    int start = channel * 16;
    int count = int(u_curveCounts[channel]);
    if (count == 0) return value;
    for (int i = 1; i < count; ++i) {
        vec2 b = u_curves[start + i].xy;
        if (value > b.x) continue;
        vec2 a = u_curves[start + i - 1].xy;
        return mix(a.y, b.y, (value - a.x) / (b.x - a.x));
    }
    return u_curves[start + count - 1].y;
}

vec3 applyHueSaturation(vec3 rgb) {
    if (all(equal(u_tone.zw, vec2_splat(0.0)))) return rgb;
    float hi = max(max(rgb.r, rgb.g), rgb.b);
    float lo = min(min(rgb.r, rgb.g), rgb.b);
    float chroma = hi - lo;
    if (chroma <= 0.0) return rgb;
    float l = (hi + lo) * 0.5;
    float capacity = 1.0 - abs(2.0 * l - 1.0);
    float saturation = clamp(chroma / capacity * (1.0 + u_tone.zw.y), 0.0, 1.0);
    float h;
    if (hi == rgb.r) h = (rgb.g - rgb.b) / chroma;
    else if (hi == rgb.g) h = (rgb.b - rgb.r) / chroma + 2.0;
    else h = (rgb.r - rgb.g) / chroma + 4.0;
    h += u_tone.zw.x / 60.0;
    vec3 ramp = clamp(abs(mod(h + vec3(0.0, 4.0, 2.0), 6.0) - 3.0) - 1.0, 0.0, 1.0);
    return l + capacity * saturation * (ramp - 0.5);
}

vec3 adjust(vec3 color) {
    if (int(u_layer.z) == 2)
        return pow(clamp((color - u_levels.x) / (u_levels.y - u_levels.x), 0.0, 1.0), vec3_splat(1.0 / u_levels.z));
    if (int(u_layer.z) == 3) return vec3(
        curveValue(curveValue(color.r, 0), 1),
        curveValue(curveValue(color.g, 0), 2),
        curveValue(curveValue(color.b, 0), 3));
    if (int(u_layer.z) == 4) return vec3_splat(dot(color, u_channelWeights.xyz) / dot(u_channelWeights.xyz, vec3_splat(1.0)));
    if (int(u_layer.z) == 6) return applyHueSaturation(color);
    return clamp((color - 0.5) * exp2(u_tone.y * 2.0) + 0.5 + u_tone.x, 0.0, 1.0);
}

// Pack straight alpha explicitly. Treat values within 1/65536 of a byte
// from a midpoint as a tie so backend floating-point contraction does not
// let the native UNORM conversion choose opposite sides of the same tie.
vec4 packRgba8(vec4 color) {
    return floor(clamp(color, 0.0, 1.0) * 255.0 + 0.5000152587890625) / 255.0;
}

void main() {
    vec2 pixel = floor(v_texcoord0 * u_tile.zw) + vec2_splat(0.5);
    vec4 dst = texture2D(s_below, pixel / u_tile.zw);
    vec3 documentPixel = vec3(pixel + u_tile.xy, 1.0);
    vec2 local = floor(vec2(dot(u_inverseX.xyz, documentPixel), dot(u_inverseY.xyz, documentPixel)));
    if (any(lessThan(local, vec2_splat(0.0))) || any(greaterThanEqual(local, u_canvas.xy))) {
        gl_FragColor = dst;
        return;
    }
    vec2 uv = (local + vec2_splat(0.5)) / u_canvas.xy;
    float amount = u_layer.x * (u_layer.w > 0.5 ? texture2D(s_mask, uv).r : 1.0);
    if (int(u_layer.z) != 0) {
        gl_FragColor = dst.a > 0.0 ? packRgba8(vec4(mix(dst.rgb, adjust(dst.rgb), amount), dst.a)) : dst;
        return;
    }
    vec4 src = texture2D(s_content, u_canvas.w > 0.5 ? pixel / u_tile.zw : uv);
    float alpha = src.a * amount;
    vec3 applied = blend(dst.rgb, src.rgb);
    if (u_canvas.z > 0.5) {
        gl_FragColor = dst.a > 0.0 ? packRgba8(vec4(mix(dst.rgb, applied, alpha), dst.a)) : dst;
        return;
    }
    float combined = alpha + dst.a * (1.0 - alpha);
    vec3 rgb = alpha * mix(src.rgb, applied, dst.a) + dst.rgb * dst.a * (1.0 - alpha);
    gl_FragColor = combined > 0.0 ? packRgba8(vec4(rgb / combined, combined)) : vec4_splat(0.0);
}
