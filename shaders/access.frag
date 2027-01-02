#version 450
#include "opxium.glsl"

// For players who see fewer colours: works out what they would not see, and puts that into the
// colours they do. opx_params.x is the kind (1 no red, 2 no green, 3 no blue). See access.h.

const mat3 SEEN[3] = mat3[](   // what is left of a colour, by column
    mat3(0.152286, 0.114503, -0.003882, 1.052583, 0.786281, -0.048116, -0.204868, 0.099216, 1.051998),
    mat3(0.367322, 0.280085, -0.011820, 0.860646, 0.672501, 0.042940, -0.227968, 0.047413, 0.968881),
    mat3(1.255528, -0.078411, 0.004733, -0.076749, 0.930809, 0.691367, -0.178779, 0.147602, 0.303900));

const mat3 MOVED[3] = mat3[](  // where what is lost goes, by column
    mat3(0.0, 0.7, 0.7, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0),
    mat3(1.0, 0.0, 0.0, 0.7, 0.0, 0.7, 0.0, 0.0, 1.0),
    mat3(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.7, 0.7, 0.0));

void main() {
    vec4 pixel = opx_pixel(uv);
    int kind = clamp(int(opx_params.x + 0.5) - 1, 0, 2);
    vec3 lost = pixel.rgb - clamp(SEEN[kind] * pixel.rgb, 0.0, 1.0);
    pixel.rgb = clamp(pixel.rgb + MOVED[kind] * lost, 0.0, 1.0);
    color = pixel;
}
