$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_below, 0);
SAMPLER2D(s_above, 1);
SAMPLER2D(s_mask, 2);
uniform vec4 u_sizeAndOffset; // pixel size (xy), layer translation (zw)
uniform vec4 u_params;        // opacity, multiply, masked

vec4 sourceOver(vec4 dst, vec4 src, float weight) {
    float a = src.a * weight;
    float combined = a + dst.a * (1.0 - a);
    vec3 mixed = u_params.y > 0.5 ? mix(src.rgb, src.rgb * dst.rgb, dst.a) : src.rgb;
    vec3 rgb = a * mixed + dst.rgb * dst.a * (1.0 - a);
    return combined > 0.0 ? vec4(rgb / combined, combined) : vec4(0.0);
}

void main() {
    vec4 dst = texture2D(s_below, v_texcoord0);
    if (dst.a == 0.0) dst = vec4(0.0);
    vec2 local = floor(v_texcoord0 * u_sizeAndOffset.xy) - u_sizeAndOffset.zw;
    if (any(lessThan(local, vec2(0.0))) || any(greaterThanEqual(local, u_sizeAndOffset.xy))) {
        gl_FragColor = dst;
        return;
    }
    vec2 uv = (local + vec2(0.5)) / u_sizeAndOffset.xy;
    float weight = u_params.x * (u_params.z > 0.5 ? texture2D(s_mask, uv).r : 1.0);
    gl_FragColor = sourceOver(dst, texture2D(s_above, uv), weight);
}
