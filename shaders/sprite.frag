#version 450
#include "opxium.glsl"

// The plain sprite shader: the picture, tinted
void main() {
    // A trimmed frame has nothing outside opx_kept, and the pixels there belong to other frames.
    // A whole one is not cut, so that its edge pixels are never lost to rounding.
    if (opx_kept != opx_rect && (any(lessThan(uv, opx_kept.xy)) || any(greaterThanEqual(uv, opx_kept.zw)))) discard;
    vec4 pixel = textureLod(opx_texture, uv, 0.0);
    if (pixel.a < 0.01) discard;
    color = pixel * tint;
}
