// What a sprite shader can use. Start yours like this:
//
//     #version 450
//     #include "opxium.glsl"
//
//     void main() {
//         vec4 pixel = opx_pixel(uv);          // the sprite's own colour at this point
//         pixel.rgb = vec3(1.0) - pixel.rgb;   // ...changed somehow
//         color = pixel * tint;
//     }
//
// The GPU runs main() once for every pixel the sprite covers. Set `color` to what it should be.

layout(set = 0, binding = 0) uniform sampler2D opx_texture;

layout(push_constant) uniform OpxPush {
    vec2  opx_screen;   // size of the window
    float opx_time;     // seconds since the game started
    float opx_srgb;     // 1 if the textures are sRGB, so that reading them gives linear light
    vec4  opx_params;   // whatever your C code put in sprite.params
};

layout(location = 0) in vec2 uv;             // this pixel's place in the texture, 0 to 1
layout(location = 1) in vec4 tint;           // sprite.color
layout(location = 2) flat in vec4 opx_rect;  // the frame's place in the texture: left, top, right, bottom
layout(location = 3) flat in vec4 opx_kept;  // the part of it that has pixels: empty edges are not kept in memory

layout(location = 0) out vec4 color;

// The colour of the sprite at a place in the texture. Outside its own frame it is see-through, so
// a shader that looks around (an outline, a wave) never picks up the next frame of the sheet. Use
// this and not texture(opx_texture, uv): where a frame is empty, other frames may be stored.
vec4 opx_pixel(vec2 at) {
    vec4 found = textureLod(opx_texture, at, 0.0);
    bool inside = all(greaterThanEqual(at, opx_kept.xy)) && all(lessThan(at, opx_kept.zw));
    return inside ? found : vec4(0.0);
}

// This pixel's place in the sprite: (0, 0) is its top left corner and (1, 1) its bottom right
vec2 opx_place() { return (uv - opx_rect.xy) / (opx_rect.zw - opx_rect.xy); }

// How the sprite goes over what is behind it: sprite.blend in your C code
layout(constant_id = 0) const int opx_blend = 0;

// Put this last if sprites use your shader with OPX_BLEND_MULTIPLY, SCREEN or SUBTRACT:
// color = opx_blended(color). See-through parts come out right then. It changes nothing for the others.
vec4 opx_blended(vec4 c) { return opx_blend >= 2 ? vec4(c.rgb * c.a, c.a) : c; }

// How far it is to the next pixel of the picture. opx_pixel(uv + opx_step() * vec2(1, 0)) is the
// pixel to the right.
vec2 opx_step() { return 1.0 / vec2(textureSize(opx_texture, 0)); }

// Bumps, for light that comes from a side. The picture is twice as wide: on the left what it looks like, on
// the right its normals (the bluish pictures that tools such as Laigter make; green is up). Load it with
// opx_assets_texture, give the sprite the left half as `src`, call opx_light_on for it, and write:
//
//     vec4 pixel = opx_pixel(uv);
//     color = vec4(pixel.rgb * opx_bumps(uv), pixel.a) * tint;
float opx_bumps(vec2 at) {
    vec3 n = textureLod(opx_texture, at + vec2(opx_rect.z - opx_rect.x, 0.0), 0.0).rgb;
    if (opx_srgb > 0.5) n = mix(n * 12.92, 1.055 * pow(n, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, n));   // the bytes as they were
    n = normalize(n * 2.0 - 1.0);
    vec3 light = normalize(vec3(opx_params.x, -opx_params.y, opx_params.z));
    return mix(1.0, max(dot(n, light), 0.0) * 1.6, opx_params.w);
}
