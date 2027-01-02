#version 450

// The patch of ground a lamp reaches, as triangles round the lamp (see src/renderer/screen.c)
layout(push_constant) uniform Push { vec2 screen; };

layout(location = 0) in vec2 inPos;     // on the screen
layout(location = 1) in vec2 inLocal;   // from the lamp, 1 at the end of its reach
layout(location = 2) in vec3 inColor;

layout(location = 0) out vec2 local;
layout(location = 1) out vec3 light;

void main() {
    gl_Position = vec4(inPos / screen * 2.0 - 1.0, 0.0, 1.0);
    local = inLocal;
    light = inColor;
}
