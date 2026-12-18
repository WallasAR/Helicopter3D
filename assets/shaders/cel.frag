#version 300 es
precision mediump float;

in vec3 v_world_pos;
in vec3 v_normal;
in vec2 v_uv;
in vec3 v_color;
in float v_fog_dist;

uniform vec3 u_light_dir;
uniform vec3 u_light_color;
uniform vec3 u_ambient_color;
uniform vec3 u_fog_color;
uniform float u_fog_near;
uniform float u_fog_far;
uniform vec3 u_cam_pos;
uniform vec3 u_rim_color;
uniform float u_rim_strength;
uniform int u_use_texture;
uniform sampler2D u_tex;

out vec4 frag_color;

void main() {
    vec3 base_color = v_color;
    if (u_use_texture != 0) {
        vec4 texel = texture(u_tex, v_uv);
        if (texel.a < 0.1) {
            discard;
        }
        base_color *= texel.rgb;
    }

    vec3 n = normalize(v_normal);
    vec3 l = normalize(-u_light_dir);
    float ndotl = max(dot(n, l), 0.0);

    // 4-band quantized cel shading
    float band = 0.28;
    if (ndotl > 0.72) {
        band = 1.0;
    } else if (ndotl > 0.42) {
        band = 0.76;
    } else if (ndotl > 0.16) {
        band = 0.52;
    }

    vec3 v = normalize(u_cam_pos - v_world_pos);
    float fresnel = pow(1.0 - max(dot(n, v), 0.0), 2.5);
    float rim_band = step(0.42, fresnel) * u_rim_strength;

    vec3 lit = base_color * (u_ambient_color + u_light_color * band) + u_rim_color * rim_band;
    float fog_denom = max(u_fog_far - u_fog_near, 0.001);
    float fog_t = clamp((v_fog_dist - u_fog_near) / fog_denom, 0.0, 1.0);
    vec3 final_rgb = mix(lit, u_fog_color, fog_t);

    frag_color = vec4(final_rgb, 1.0);
}
