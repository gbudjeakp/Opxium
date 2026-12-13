#include "scripts/features.h"
#include <math.h>

#define WORLD_W 96
#define WORLD_H 54
#define WALK_SPEED 14.0f     // tiles per second
#define WALKER_RADIUS 0.35f  // in tiles

static const OPXPathOptions* path_options(const Worlds* w) {
    static OPXPathOptions options;
    options = opx_path_default_options();
    options.jumpPoints = w->kind != WORLD_ISLAND;   // caves and rooms are flat, where it is fastest
    return &options;
}

static void generate(Worlds* w) {
    opx_path_cancel(&w->paths, w->ticket);
    w->ticket = 0;
    w->routeLength = w->pathLength = w->pathNext = 0;

    OPXRoom first = {0};
    if (w->kind == WORLD_ISLAND) {
        OPXTerrainParams terrain = opx_terrain_default_params();
        terrain.seed = w->seed;
        opx_terrain_generate(&w->map, &terrain);

        OPXBiomeParams biomes = opx_biomes_default_params();
        biomes.seed = w->seed;
        opx_biomes_apply(&w->map, &biomes);

        OPXRiverParams rivers = opx_rivers_default_params();   // last, so they run through the biomes
        rivers.seed = w->seed;
        rivers.count = 5;
        opx_rivers_carve(&w->map, &rivers);
    } else if (w->kind == WORLD_CAVE) {
        OPXCaveParams cave = opx_cave_default_params();
        cave.seed = w->seed;
        opx_cave_generate(&w->map, &cave);
    } else {
        OPXRoomParams rooms = opx_rooms_default_params();
        rooms.seed = w->seed;
        rooms.attempts = 120;
        rooms.corridorWidth = 2;
        opx_rooms_generate(&w->map, &rooms, &first, 1);
    }

    // Start in the first room, or on the open tile nearest the middle
    OPXTileCoord start = {first.x, first.y};
    int best = -1;
    for (int y = 0; y < WORLD_H && w->kind != WORLD_ROOMS; y++) {
        for (int x = 0; x < WORLD_W; x++) {
            int d = (x - WORLD_W / 2) * (x - WORLD_W / 2) + (y - WORLD_H / 2) * (y - WORLD_H / 2);
            if (opx_tilemap_is_blocked(&w->map, x, y) || (best >= 0 && d >= best)) continue;
            best = d;
            start = (OPXTileCoord){x, y};
        }
    }
    w->walker = opx_tilemap_tile_center(&w->map, start);
}

bool worlds_init(Worlds* w) {
    opx_path_queue_init(&w->paths, 400);
    if (!opx_tilemap_create(&w->map, WORLD_W, WORLD_H, 1.0f)) return false;
    w->seed = 4;
    generate(w);
    return true;
}

void worlds_shutdown(Worlds* w) {
    opx_path_queue_destroy(&w->paths);
    opx_tilemap_destroy(&w->map);
}

void worlds_update(Worlds* w, OpxiumEngine* engine, bool mouseFree) {
    const OPXInput* in = &engine->input;
    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_FLAT;
    cam->position   = vec2(WORLD_W * 0.5f, WORLD_H * 0.5f);
    cam->zoom       = fmaxf(1.0f, fminf(cam->viewW / WORLD_W, cam->viewH / WORLD_H));   // fit the window

    if (opx_action_pressed(in, "regenerate")) {
        w->kind = (WorldKind)((w->kind + 1) % WORLD_KINDS);
        if (w->kind == WORLD_ISLAND) w->seed++;
        generate(w);
    }

    // Hold the mouse button to send the walker somewhere
    OPXTileCoord goal;
    bool click = mouseFree && glfwGetMouseButton(engine->window.handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    if (click && !w->ticket && opx_tilemap_pick(&w->map, cam, in->mouse, &goal))
        w->ticket = opx_path_request(&w->paths, &w->map, opx_tilemap_world_to_tile(&w->map, w->walker), goal, path_options(w));

    opx_path_queue_update(&w->paths);
    if (!w->ticket) return;
    int count;
    OPXPathStatus status = opx_path_poll(&w->paths, w->ticket, w->route, PATH_MAX_TILES, &count);
    if (status == OPX_PATH_PENDING) return;
    if (status == OPX_PATH_TOO_LONG) opx_path_cancel(&w->paths, w->ticket);
    w->ticket = 0;
    if (status != OPX_PATH_FOUND) return;
    w->routeLength = count;
    for (int i = 0; i < count; i++) w->path[i] = w->route[i];
    w->pathLength = opx_path_smooth(&w->map, path_options(w), WALKER_RADIUS, w->path, count);
    w->pathNext = 0;
}

void worlds_fixed_update(Worlds* w, float dt) {
    float left = WALK_SPEED * dt;
    while (left > 0.0f && w->pathNext < w->pathLength) {
        Vec2 way = vec2_sub(opx_tilemap_tile_center(&w->map, w->path[w->pathNext]), w->walker);
        float distance = vec2_len(way);
        if (distance <= left) {
            w->walker = vec2_add(w->walker, way);
            w->pathNext++;
        } else {
            w->walker = vec2_add(w->walker, vec2_scale(way, left / distance));
        }
        left -= distance;
    }
}

void worlds_draw(Worlds* w, OpxiumEngine* engine) {
    static const uint8_t land[8][3] = {{44, 92, 160}, {222, 205, 140}, {104, 170, 88}, {128, 128, 134}, {238, 242, 248},
                                       {46, 112, 66}, {92, 110, 62}, {214, 168, 96}};
    static const uint8_t cave[2][3] = {{150, 132, 110}, {52, 46, 56}}, rooms[2][3] = {{170, 160, 190}, {44, 42, 64}};
    static const uint8_t zigzag[3] = {250, 250, 250}, straight[3] = {250, 90, 90}, walker[3] = {250, 220, 90};

    OPXTileCoord here = opx_tilemap_world_to_tile(&w->map, w->walker);
    for (int y = 0; y < WORLD_H; y++) {
        for (int x = 0; x < WORLD_W; x++) {
            const OPXTile* t = opx_tilemap_at(&w->map, x, y);
            const uint8_t* base = w->kind == WORLD_ISLAND ? land[t->id % 8] : (w->kind == WORLD_CAVE ? cave : rooms)[t->id % 2];
            // Tiles the walker cannot see are darker. Eyes 1.5 levels up see over small steps
            float light = opx_tilemap_line_of_sight(&w->map, here, (OPXTileCoord){x, y}, w->kind == WORLD_ISLAND ? 1.5f : 0.5f, 0) ? 1.0f : 0.55f;
            if (w->kind == WORLD_ISLAND) light *= 0.82f + 0.03f * (float)t->height;
            uint8_t color[3];
            for (int i = 0; i < 3; i++) color[i] = (uint8_t)((float)base[i] * fminf(light, 1.0f));
            draw_world_rect(engine, (float)x, (float)y, 1, 1, color, OPX_LAYER_GROUND);
        }
    }

    for (int i = 0; i < w->routeLength; i++)
        draw_world_rect(engine, (float)w->route[i].x + 0.4f, (float)w->route[i].y + 0.4f, 0.2f, 0.2f, zigzag, OPX_LAYER_OBJECTS);
    for (int i = 1; i < w->pathLength; i++)
        draw_world_line(engine, opx_tilemap_tile_center(&w->map, w->path[i - 1]), opx_tilemap_tile_center(&w->map, w->path[i]), straight);
    draw_world_rect(engine, w->walker.x - WALKER_RADIUS, w->walker.y - WALKER_RADIUS, WALKER_RADIUS * 2, WALKER_RADIUS * 2,
                    walker, OPX_LAYER_OVERLAY);
}
