#version 450
#include "opxium.glsl"

// Mixes the sprite towards white. The C code says how much with sprite.params[0], from 0 to 1.
void main() {
    vec4 pixel = opx_pixel(uv);
    pixel.rgb = mix(pixel.rgb, vec3(1.0), opx_params.x);
    color = pixel * tint;
}
