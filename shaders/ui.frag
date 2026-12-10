#version 450

layout(set = 0, binding = 0) uniform sampler2D atlas;

layout(location = 0) in vec2 fragUV;
layout(location = 1) in vec4 fragColor;

layout(location = 0) out vec4 outColor;

void main() {
    // Atlas is single-channel coverage; rects sample a fully-white texel
    outColor = vec4(fragColor.rgb, fragColor.a * texture(atlas, fragUV).r);
}
