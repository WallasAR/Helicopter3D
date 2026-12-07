#version 300 es
precision mediump float;

in vec2 v_uv;
in vec4 v_color;

uniform int u_use_texture;
uniform sampler2D u_tex;

out vec4 frag_color;

void main() {
    vec4 col = v_color;
    if (u_use_texture != 0) {
        col *= texture(u_tex, v_uv);
    }
    if (col.a <= 0.01) {
        discard;
    }
    frag_color = col;
}
