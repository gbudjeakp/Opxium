#version 450

// Tiles of a map kept on the GPU: one tile image per instance, placed from where it is on the map
// and where the camera is, the same way the CPU places a sprite for it (see tilemap_draw.c), so
// both give the same pixels. Animated tiles pick their frame here.

// The first part is the block every sprite shader knows (include/opxium.glsl)
layout(push_constant) uniform TilePush {
    vec2  opx_screen;
    float opx_time;
    float opx_unused;
    vec4  opx_params;
    vec2  camera;        // where the camera looks, in world units
    vec2  middle;        // the middle of the screen, shaking included
    float zoom;
    float tileSize;
    float heightScale;   // screen pixels a level of height lifts a tile (0 for a flat map)
    float frameCount;    // frames in the sheet
    vec2  cell;          // size of a frame in pixels
    vec2  stride;        // from one frame to the next: cell and spacing
    vec2  start;         // the first frame's top left in the image: margin and place in an atlas page
    vec2  image;         // size of the image the texture is in
    float columns;       // frames across the sheet
};

layout(location = 0) in vec4 inTile;     // tile x, tile y, level, frame
layout(location = 1) in vec4 inMotion;   // frames, frames a second, shade, unused

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 tint;
layout(location = 2) flat out vec4 opx_rect;
layout(location = 3) flat out vec4 opx_kept;
layout(location = 4) flat out float solid;

const vec2 CORNERS[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));

// As C's roundf: halves go away from zero
float round_away(float v) { return sign(v) * floor(abs(v) + 0.5); }

void main() {
    vec2 corner = CORNERS[gl_VertexIndex];

    // Both edges on whole pixels, so neighbouring tiles never leave a gap
    precise float lift = inTile.z * heightScale;
    precise float ax = (inTile.x * tileSize - camera.x) * zoom + middle.x;
    precise float ay = ((inTile.y * tileSize - camera.y) - lift) * zoom + middle.y;
    precise float bx = ((inTile.x + 1.0) * tileSize - camera.x) * zoom + middle.x;
    precise float by = (((inTile.y + 1.0) * tileSize - camera.y) - lift) * zoom + middle.y;
    vec2 a = vec2(round_away(ax), round_away(ay));
    vec2 b = vec2(round_away(bx), round_away(by));
    vec2 pos = a + corner * (b - a);
    gl_Position = vec4(pos / opx_screen * 2.0 - 1.0, 0.0, 1.0);

    float frame = inTile.w;
    if (inMotion.x > 1.0) {
        float moved = frame + floor(mod(opx_time * inMotion.y, inMotion.x));
        if (moved < frameCount) frame = moved;
    }
    float row = floor(frame / columns);
    float col = frame - row * columns;
    vec2 topLeft = start + vec2(col, row) * stride;
    vec4 rect = vec4(topLeft / image, (topLeft + cell) / image);
    uv = mix(rect.xy, rect.zw, corner);
    tint = vec4(vec3(inMotion.z), 1.0);
    solid = 0.0;
    opx_rect = rect;
    opx_kept = rect;
}
