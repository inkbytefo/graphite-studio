$input v_texcoord0
#include <bgfx_shader.sh>

SAMPLER2D(s_preview, 0);
uniform vec4 u_previewUv;

void main() {
    gl_FragColor = texture2D(s_preview, u_previewUv.xy + v_texcoord0 * u_previewUv.zw);
}
