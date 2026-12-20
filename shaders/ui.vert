#version 450

layout(push_constant) uniform Push {
    vec2 screenSize;
} push;

layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec4 inBox;
layout(location = 4) in vec4 inRadii;
layout(location = 5) in vec4 inExtra;
layout(location = 6) in float inKind;

layout(location = 0) out vec2 fragUV;
layout(location = 1) out vec4 fragColor;
layout(location = 2) out vec2 fragAt;
layout(location = 3) flat out vec2 fragHalf;
layout(location = 4) flat out vec4 fragRadii;
layout(location = 5) flat out vec4 fragExtra;
layout(location = 6) flat out int fragKind;

void main() {
    vec2 ndc = inPos / push.screenSize * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    fragUV = inUV;
    fragColor = inColor;
    fragAt = inBox.xy;
    fragHalf = inBox.zw;
    fragRadii = inRadii;
    fragExtra = inExtra;
    fragKind = int(inKind + 0.5);
}
