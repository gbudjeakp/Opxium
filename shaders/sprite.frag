#version 450
#include "opxium.glsl"

// The plain sprite shader: the picture, tinted
void main() {
    vec4 pixel = texture(opx_texture, uv);
    if (pixel.a < 0.01) discard;
    color = pixel * tint;
}
