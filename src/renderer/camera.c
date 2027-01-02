#include "opxium/camera.h"
#include "opxium/tilemap.h"
#include <math.h>

OPXCamera opx_camera_default(void) {
    OPXCamera cam = {0};
    cam.projection  = OPX_PROJ_FLAT;
    cam.zoom        = 1.0f;
    cam.tileSize    = 16.0f;
    cam.heightScale = 8.0f;
    cam.isoTileW    = 64.0f;
    cam.isoTileH    = 32.0f;
    return cam;
}

// World ground position to the unzoomed, uncentred projected plane
static Vec2 project_plane(const OPXCamera* cam, Vec2 p) {
    if (cam->projection != OPX_PROJ_ISO) return p;
    float tx = p.x / cam->tileSize, ty = p.y / cam->tileSize;
    return vec2((tx - ty) * cam->isoTileW * 0.5f, (tx + ty) * cam->isoTileH * 0.5f);
}

static float height_pixels(const OPXCamera* cam, float z) {
    return cam->projection == OPX_PROJ_FLAT ? 0.0f : z * cam->heightScale;
}

Vec2 opx_camera_world_to_screen(const OPXCamera* cam, Vec3 world) {
    Vec2 p = project_plane(cam, vec2(world.x, world.y));
    Vec2 c = project_plane(cam, cam->position);
    float sx = (p.x - c.x) * cam->zoom + cam->viewW * 0.5f + cam->shake.x;
    float sy = (p.y - c.y - height_pixels(cam, world.z)) * cam->zoom + cam->viewH * 0.5f + cam->shake.y;
    return vec2(sx, sy);
}

Vec2 opx_camera_screen_to_world(const OPXCamera* cam, Vec2 screen, float z) {
    Vec2 c = project_plane(cam, cam->position);
    float px = (screen.x - cam->shake.x - cam->viewW * 0.5f) / cam->zoom + c.x;
    float py = (screen.y - cam->shake.y - cam->viewH * 0.5f) / cam->zoom + c.y + height_pixels(cam, z);
    if (cam->projection != OPX_PROJ_ISO) return vec2(px, py);

    // Invert px = (tx - ty) * w/2, py = (tx + ty) * h/2
    float a = px / (cam->isoTileW * 0.5f);
    float b = py / (cam->isoTileH * 0.5f);
    return vec2((a + b) * 0.5f * cam->tileSize, (b - a) * 0.5f * cam->tileSize);
}

Vec2 opx_camera_turn(const OPXCamera* cam, Vec2 direction) {
    if (cam->projection != OPX_PROJ_ISO) return direction;
    const float a = direction.x / cam->isoTileW, b = direction.y / cam->isoTileH;
    return vec2_scale(vec2_norm(vec2(a + b, b - a)), vec2_len(direction));
}

static float ground_height(const OPXTilemap* map, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t ? (float)t->height : 0.0f;
}

// Raised tiles are drawn at the depth x + y of their corner (see tilemap_draw.c). Something that
// stands on a tile goes after that tile, and after the two in front of it if they are no higher than
// its feet, so that its feet are not cut off; but before them if they are, since they hide it.
static float iso_depth_on(const OPXCamera* cam, Vec3 world) {
    const float x = world.x / cam->tileSize, y = world.y / cam->tileSize;
    const float tx = floorf(x), ty = floorf(y);
    const bool hidden = ground_height(cam->ground, (int)tx + 1, (int)ty) > world.z + 0.5f ||
                        ground_height(cam->ground, (int)tx, (int)ty + 1) > world.z + 0.5f;
    return tx + ty + (hidden ? 0.5f : 1.1f) + 0.15f * (x - tx + y - ty) + world.z * 0.001f;
}

float opx_camera_depth(const OPXCamera* cam, Vec3 world) {
    if (cam->projection == OPX_PROJ_ISO && cam->ground && cam->ground->tiles) return iso_depth_on(cam, world);
    if (cam->projection == OPX_PROJ_ISO) return (world.x + world.y) / cam->tileSize + world.z * 0.001f;
    return world.y + world.z * 0.001f;
}

void opx_camera_follow(OPXCamera* cam, Vec2 target, float dt, float speed) {
    if (speed <= 0.0f || dt <= 0.0f) { cam->position = target; return; }
    float t = 1.0f - expf(-speed * dt);
    cam->position = vec2_add(cam->position, vec2_scale(vec2_sub(target, cam->position), t));
}

void opx_camera_clamp(OPXCamera* cam, Vec2 worldMin, Vec2 worldMax) {
    if (cam->projection == OPX_PROJ_ISO) {
        cam->position.x = fminf(fmaxf(cam->position.x, worldMin.x), worldMax.x);
        cam->position.y = fminf(fmaxf(cam->position.y, worldMin.y), worldMax.y);
        return;
    }
    float halfW = cam->viewW * 0.5f / cam->zoom;
    float halfH = cam->viewH * 0.5f / cam->zoom;
    float minX = worldMin.x + halfW, maxX = worldMax.x - halfW;
    float minY = worldMin.y + halfH, maxY = worldMax.y - halfH;
    cam->position.x = minX > maxX ? (worldMin.x + worldMax.x) * 0.5f : fminf(fmaxf(cam->position.x, minX), maxX);
    cam->position.y = minY > maxY ? (worldMin.y + worldMax.y) * 0.5f : fminf(fmaxf(cam->position.y, minY), maxY);
}
