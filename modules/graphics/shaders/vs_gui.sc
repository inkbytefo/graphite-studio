$input a_position, a_texcoord0, a_color0
$output v_texcoord0, v_color0
#include <bgfx_shader.sh>

uniform vec4 u_guiTransform;
void main() {
    gl_Position = vec4(a_position * u_guiTransform.xy + u_guiTransform.zw, 0.0, 1.0);
    v_texcoord0 = a_texcoord0;
    v_color0 = a_color0;
}
