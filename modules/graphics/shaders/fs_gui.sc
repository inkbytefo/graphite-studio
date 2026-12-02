$input v_texcoord0, v_color0
#include <bgfx_shader.sh>

SAMPLER2D(s_gui, 0);
uniform vec4 u_guiMode;
void main() {
    vec4 color = texture2D(s_gui, v_texcoord0);
    if (u_guiMode.x > 0.5) color = vec4(color.rrr, 1.0);
    gl_FragColor = v_color0 * color;
}
