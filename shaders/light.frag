#version 450

layout(location = 0) in vec2 local;
layout(location = 1) in vec3 light;
layout(location = 0) out vec4 color;

// Full in the middle, softly nothing at the end of its reach
void main() {
    float left = max(1.0 - dot(local, local), 0.0);
    color = vec4(light * left * left, 1.0);
}
