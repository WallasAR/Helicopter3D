#version 300 es
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;

uniform mat4 u_view;
uniform mat4 u_proj;

out vec2 v_uv;
out vec4 v_color;
out float v_fog_dist;

void main() {
    vec4 view_pos = u_view * vec4(a_pos, 1.0);
    v_uv = a_uv;
    v_color = a_color;
    v_fog_dist = length(view_pos.xyz);
    gl_Position = u_proj * view_pos;
}
