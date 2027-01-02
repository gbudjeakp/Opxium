#version 450

// The same block as in include/opxium.glsl
layout(push_constant) uniform OpxPush {
    vec2  opx_screen;
    float opx_time;
    float opx_unused;
    vec4  opx_params;
};

// One sprite per instance; its six corners (two triangles) are made here
layout(location = 0) in vec4 inPosSize;           // screen position of the origin, size
layout(location = 1) in vec4 inOriginTurnFlip;    // origin in pixels, rotation, flip (1: x, 2: y, 4: solid)
layout(location = 2) in vec4 inRect;              // frame in the texture: left, top, right, bottom
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inKept;              // the part of inRect that has pixels

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 tint;
layout(location = 2) flat out vec4 opx_rect;
layout(location = 3) flat out vec4 opx_kept;
layout(location = 4) flat out float solid;

const vec2 CORNERS[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));

void main() {
    vec2 corner = CORNERS[gl_VertexIndex];
    vec2 local = corner * inPosSize.zw - inOriginTurnFlip.xy;
    float c = cos(inOriginTurnFlip.z), s = sin(inOriginTurnFlip.z);
    vec2 pos = inPosSize.xy + vec2(local.x * c - local.y * s, local.x * s + local.y * c);
    gl_Position = vec4(pos / opx_screen * 2.0 - 1.0, 0.0, 1.0);

    int flip = int(inOriginTurnFlip.w + 0.5);
    vec2 t = vec2((flip & 1) != 0 ? 1.0 - corner.x : corner.x, (flip & 2) != 0 ? 1.0 - corner.y : corner.y);
    uv = mix(inRect.xy, inRect.zw, t);
    solid = (flip & 4) != 0 ? 1.0 : 0.0;
    tint = inColor;
    opx_rect = inRect;
    opx_kept = inKept;
}
