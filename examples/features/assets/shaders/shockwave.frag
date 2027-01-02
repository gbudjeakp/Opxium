#version 450
#include "opxium.glsl"

// A ring that bends the picture as it runs outwards. params: where it began (0 to 1 across and down
// the screen), its age (0 to 1), and how much wider than high the screen is
void main() {
    vec2  away = (uv - opx_params.xy) * vec2(opx_params.w, 1.0);
    float far  = length(away);
    float ring = smoothstep(0.08, 0.0, abs(far - opx_params.z * 0.7)) * (1.0 - opx_params.z);
    vec2  bent = uv - normalize(away + 1e-5) * ring * 0.04;
    color = opx_pixel(clamp(bent, vec2(0.0), vec2(0.9999)));
    color.rgb += ring * 0.12;
}
