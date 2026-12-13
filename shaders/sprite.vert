#version 450

// The same block as in include/opxium.glsl
layout(push_constant) uniform OpxPush {
    vec2  opx_screen;
    float opx_time;
    float opx_unused;
    vec4  opx_params;
};

layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec4 inRect;

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 tint;
layout(location = 2) flat out vec4 opx_rect;

void main() {
    vec2 ndc = inPos / opx_screen * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    uv = inUV;
    tint = inColor;
    opx_rect = inRect;
}
