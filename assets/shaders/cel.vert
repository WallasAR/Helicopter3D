#version 300 es
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec3 a_color;

uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_proj;

out vec3 v_world_pos;
out vec3 v_normal;
out vec2 v_uv;
out vec3 v_color;
out float v_fog_dist;

void main() {
    vec4 world_pos = u_model * vec4(a_pos, 1.0);
    vec4 view_pos = u_view * world_pos;
    v_world_pos = world_pos.xyz;
    v_normal = mat3(u_model) * a_normal;
    v_uv = a_uv;
    v_color = a_color;
    v_fog_dist = length(view_pos.xyz);
    gl_Position = u_proj * view_pos;
}
