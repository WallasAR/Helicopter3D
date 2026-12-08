#version 300 es
precision mediump float;

in vec2 v_uv;
in vec4 v_color;
in float v_fog_dist;

uniform sampler2D u_tex;
uniform vec3 u_fog_color;
uniform float u_fog_near;
uniform float u_fog_far;

out vec4 frag_color;

void main() {
    vec4 texel = texture(u_tex, v_uv) * v_color;
    if (texel.a <= 0.02) {
        discard;
    }
    float fog_denom = max(u_fog_far - u_fog_near, 0.001);
    float fog_t = clamp((v_fog_dist - u_fog_near) / fog_denom, 0.0, 1.0);
    vec3 rgb = mix(texel.rgb, u_fog_color, fog_t);
    frag_color = vec4(rgb, texel.a);
}
