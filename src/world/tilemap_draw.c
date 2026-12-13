#include "opxium/tilemap_draw.h"
#include <math.h>

OPXTileDrawOptions opx_tile_draw_options(void) {
    OPXTileDrawOptions o = {0};
    o.skipId    = -1;
    o.sideShade = 150;
    o.heightShade = 14;
    o.layer     = OPX_LAYER_GROUND;
    return o;
}

void opx_tilemap_visible_range(const OPXTilemap* map, const OPXCamera* cam,
                               int* minX, int* minY, int* maxX, int* maxY) {
    int maxH = 0;
    for (int i = 0; i < map->width * map->height; i++)
        if (map->tiles[i].height > maxH) maxH = map->tiles[i].height;

    float lift = (cam->projection == OPX_PROJ_FLAT) ? 0.0f : (float)maxH * cam->heightScale;

    // Bounding box of the four screen corners in world space, widened for raised tiles
    Vec2 corners[4] = {
        opx_camera_screen_to_world(cam, vec2(0, 0), 0),
        opx_camera_screen_to_world(cam, vec2(cam->viewW, 0), 0),
        opx_camera_screen_to_world(cam, vec2(0, cam->viewH + lift * cam->zoom), 0),
        opx_camera_screen_to_world(cam, vec2(cam->viewW, cam->viewH + lift * cam->zoom), 0),
    };
    float x0 = corners[0].x, x1 = corners[0].x, y0 = corners[0].y, y1 = corners[0].y;
    for (int i = 1; i < 4; i++) {
        x0 = fminf(x0, corners[i].x); x1 = fmaxf(x1, corners[i].x);
        y0 = fminf(y0, corners[i].y); y1 = fmaxf(y1, corners[i].y);
    }

    float ts = map->tileSize;
    int pad = cam->projection == OPX_PROJ_ISO ? 2 : 1;
    *minX = (int)floorf(x0 / ts) - pad;
    *minY = (int)floorf(y0 / ts) - pad;
    *maxX = (int)floorf(x1 / ts) + pad;
    *maxY = (int)floorf(y1 / ts) + pad;
    if (*minX < 0) *minX = 0;
    if (*minY < 0) *minY = 0;
    if (*maxX > map->width - 1) *maxX = map->width - 1;
    if (*maxY > map->height - 1) *maxY = map->height - 1;
}

static int height_at(const OPXTilemap* map, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t ? t->height : 0;
}

// One tile image at the given height level. `shade` darkens it for cliff faces.
static void draw_one(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* ts,
                     const OPXCamera* cam, int x, int y, float level, int frame, uint8_t shade,
                     int layer) {
    OPXSpriteDraw s = opx_sprite(ts->texture, 0, 0);
    for (int i = 0; i < ts->effectCount; i++) {
        const OPXTileEffect* e = &ts->effects[i];
        if (e->id != frame) continue;
        s.shader = e->shader;
        if (e->frames > 1) {
            int moved = frame + (int)fmodf(r->time * e->fps, (float)e->frames);
            if (moved < opx_sheet_frame_count(&ts->sheet)) frame = moved;
        }
        break;
    }
    s.src   = opx_sheet_frame(&ts->sheet, frame);
    s.layer = layer;
    // Same depth scale as objects (see opx_camera_depth) so both can share a layer
    s.depth = opx_camera_depth(cam, vec3(x * map->tileSize, y * map->tileSize, level));
    s.color[0] = s.color[1] = s.color[2] = shade;

    if (cam->projection == OPX_PROJ_ISO) {
        // Anchor the bottom middle of the image on the bottom point of the tile's diamond
        Vec2 centre = opx_camera_world_to_screen(
            cam, vec3((x + 0.5f) * map->tileSize, (y + 0.5f) * map->tileSize, level));
        float w = cam->isoTileW * cam->zoom;
        s.pos    = vec2(roundf(centre.x), roundf(centre.y + cam->isoTileH * 0.5f * cam->zoom));
        s.size   = vec2(w, ts->sheet.cellH * (cam->isoTileW / (float)ts->sheet.cellW) * cam->zoom);
        s.origin = vec2(0.5f, 1.0f);
    } else {
        // Snap both edges to whole pixels so neighbouring tiles never leave hairline gaps
        Vec2 a = opx_camera_world_to_screen(cam, vec3(x * map->tileSize, y * map->tileSize, level));
        Vec2 b = opx_camera_world_to_screen(cam, vec3((x + 1) * map->tileSize, (y + 1) * map->tileSize, level));
        float x0 = roundf(a.x), y0 = roundf(a.y);
        s.pos    = vec2(x0, y0);
        s.size   = vec2(roundf(b.x) - x0, roundf(b.y) - y0);
        s.origin = vec2(0, 0);
    }
    opx_sprite_draw(r, &s);
}

void opx_tilemap_draw(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* tileset,
                      const OPXCamera* cam, const OPXTileDrawOptions* options) {
    OPXTileDrawOptions opt = options ? *options : opx_tile_draw_options();
    if (!map || !map->tiles || !tileset || tileset->sheet.cellW <= 0) return;

    int minX, minY, maxX, maxY;
    opx_tilemap_visible_range(map, cam, &minX, &minY, &maxX, &maxY);
    const bool raised = cam->projection != OPX_PROJ_FLAT;

    int maxHeight = 0;
    for (int i = 0; raised && i < map->width * map->height; i++)
        if (map->tiles[i].height > maxHeight) maxHeight = map->tiles[i].height;

    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            const OPXTile* tile = &map->tiles[y * map->width + x];
            if ((int)tile->id == opt.skipId) continue;
            int frame = tile->id;
            if (frame >= opx_sheet_frame_count(&tileset->sheet)) continue;

            int h = raised ? tile->height : 0;
            if (h > 0) {
                // Cliff faces: from the lowest neighbour on the visible sides up to the top tile
                int south = height_at(map, x, y + 1);
                int east  = cam->projection == OPX_PROJ_ISO ? height_at(map, x + 1, y) : south;
                int low   = south < east ? south : east;
                for (int lvl = low; lvl < h; lvl++)
                    draw_one(r, map, tileset, cam, x, y, (float)lvl, frame, opt.sideShade, opt.layer);
            }
            int top = 255 - (int)opt.heightShade * (maxHeight - h);
            if (top < 140) top = 140;
            draw_one(r, map, tileset, cam, x, y, (float)h, frame, (uint8_t)top, opt.layer);
        }
    }
}
