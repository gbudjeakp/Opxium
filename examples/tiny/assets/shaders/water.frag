#version 450
#include "opxium.glsl"

// Water: light bands that drift across the tile. main() runs once for every pixel.
void main() {
    vec4 pixel = opx_pixel(uv);
    vec2 place = floor(gl_FragCoord.xy / 10.0);   // where on the screen, so the bands join up between tiles
    float band = sin(place.x * 0.4 + opx_time * 1.6) + sin(place.y * 0.7 - opx_time * 1.1);
    pixel.rgb += 0.05 * band;
    color = pixel * tint;
}
