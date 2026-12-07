#version 300 es
precision mediump float;

in vec2 v_uv;
uniform sampler2D u_tex;

out vec4 frag_color;

void main() {
    frag_color = texture(u_tex, v_uv);
}
