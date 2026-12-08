#version 300 es
precision mediump float;

in vec3 v_ray_dir;

uniform vec3 u_sky_zenith;
uniform vec3 u_sky_horizon;
uniform vec3 u_fog_color;

out vec4 frag_color;

void main() {
    vec3 dir = normalize(v_ray_dir);
    float up = clamp(dir.y, 0.0, 1.0);
    float sky_t = pow(up, 0.65);
    vec3 col = mix(u_sky_horizon, u_sky_zenith, sky_t);
    // Subtle horizon blend with map fog color near y = 0
    float fog_band = 1.0 - smoothstep(0.0, 0.14, abs(dir.y));
    col = mix(col, u_fog_color, fog_band * 0.65);
    frag_color = vec4(col, 1.0);
}
