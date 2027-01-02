#include "opxium/scene.h"
#include "opxium/engine.h"
#include "opxium/assets.h"
#include "opxium/level.h"
#include "opxium/mapfile.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_string(char* dst, size_t capacity, const cJSON* item) {
    snprintf(dst, capacity, "%s", cJSON_IsString(item) ? item->valuestring : "");
}

static float number_or(const cJSON* item, float fallback) {
    return cJSON_IsNumber(item) ? (float)item->valuedouble : fallback;
}

// An optional [r, g, b]. False if it is there but wrong.
static bool read_color(const cJSON* doc, const char* key, const char* scene, bool* has, uint8_t out[3]) {
    const cJSON* list = cJSON_GetObjectItemCaseSensitive(doc, key);
    if (!list) return true;
    bool good = cJSON_IsArray(list) && cJSON_GetArraySize(list) == 3;
    for (int i = 0; good && i < 3; i++) {
        const cJSON* c = cJSON_GetArrayItem(list, i);
        good = cJSON_IsNumber(c) && c->valuedouble >= 0 && c->valuedouble <= 255;
        if (good) out[i] = (uint8_t)c->valuedouble;
    }
    if (!good) fprintf(stderr, "[Opxium Scene] %s: \"%s\" must be [r, g, b] with values 0-255\n", scene, key);
    *has = good;
    return good;
}

// World positions need the map's tile size, which is only known once the map is loaded
static void place_entities(OPXScene* scene, float tileSize, const OPXTilemap* map) {
    for (int i = 0; i < scene->entityCount; i++) {
        OPXSceneEntity* e = &scene->entities[i];
        if (!e->hasPosition) {
            e->position.x = ((float)e->tileX + 0.5f) * tileSize;
            e->position.y = ((float)e->tileY + 0.5f) * tileSize;
        }
        if (!e->hasZ) {
            const OPXTile* t = map ? opx_tilemap_at(map, e->tileX, e->tileY) : NULL;
            e->position.z = t ? (float)t->height : 0.0f;
        }
    }
}

bool opx_scene_parse(OPXScene* scene, const char* name, const char* json) {
    memset(scene, 0, sizeof(*scene));
    snprintf(scene->name, sizeof(scene->name), "%s", name ? name : "");
    scene->zoom = 1.0f;
    scene->heightScale = 8.0f;
    scene->tileW = scene->tileH = 16;
    scene->music.id = OPX_INVALID_SOUND.id;

    cJSON* doc = cJSON_Parse(json);
    if (!doc) {
        fprintf(stderr, "[Opxium Scene] %s: not valid JSON\n", scene->name);
        return false;
    }
    scene->document = doc;

    const cJSON* mode = cJSON_GetObjectItemCaseSensitive(doc, "mode");
    if (mode) {
        if (cJSON_IsString(mode) && strcmp(mode->valuestring, "topdown25d") == 0) scene->mode = OPX_SCENE_TOPDOWN_25D;
        else if (cJSON_IsString(mode) && strcmp(mode->valuestring, "sideview2d") == 0) scene->mode = OPX_SCENE_SIDEVIEW_2D;
        else if (cJSON_IsString(mode) && strcmp(mode->valuestring, "isometric") == 0) scene->mode = OPX_SCENE_ISOMETRIC;
        else {
            fprintf(stderr, "[Opxium Scene] %s: mode must be \"topdown25d\", \"sideview2d\" or \"isometric\"\n", scene->name);
            goto fail;
        }
    }

    const cJSON* tilemap = cJSON_GetObjectItemCaseSensitive(doc, "tilemap");
    if (!cJSON_IsString(tilemap) || !tilemap->valuestring[0]) {
        fprintf(stderr, "[Opxium Scene] %s: needs a \"tilemap\" file name (under assets/)\n", scene->name);
        goto fail;
    }
    copy_string(scene->tilemapFile, sizeof(scene->tilemapFile), tilemap);

    const cJSON* tileset = cJSON_GetObjectItemCaseSensitive(doc, "tileset");
    if (tileset) {
        const cJSON* texture = cJSON_GetObjectItemCaseSensitive(tileset, "texture");
        if (!cJSON_IsString(texture) || !texture->valuestring[0]) {
            fprintf(stderr, "[Opxium Scene] %s: \"tileset\" needs a \"texture\" file name\n", scene->name);
            goto fail;
        }
        copy_string(scene->tilesetFile, sizeof(scene->tilesetFile), texture);
        scene->tileW       = (int)number_or(cJSON_GetObjectItemCaseSensitive(tileset, "tileW"), 16);
        scene->tileH       = (int)number_or(cJSON_GetObjectItemCaseSensitive(tileset, "tileH"), 16);
        scene->tileSpacing = (int)number_or(cJSON_GetObjectItemCaseSensitive(tileset, "spacing"), 0);
        scene->diamondH    = number_or(cJSON_GetObjectItemCaseSensitive(tileset, "diamondH"), 0);
        if (scene->tileW < 1 || scene->tileH < 1 || scene->tileSpacing < 0) {
            fprintf(stderr, "[Opxium Scene] %s: tileset sizes must be positive\n", scene->name);
            goto fail;
        }
    }

    const cJSON* camera = cJSON_GetObjectItemCaseSensitive(doc, "camera");
    if (camera) {
        scene->zoom        = number_or(cJSON_GetObjectItemCaseSensitive(camera, "zoom"), 1.0f);
        scene->heightScale = number_or(cJSON_GetObjectItemCaseSensitive(camera, "heightScale"), 8.0f);
        if (scene->zoom <= 0.0f) { fprintf(stderr, "[Opxium Scene] %s: zoom must be positive\n", scene->name); goto fail; }
    }

    copy_string(scene->musicFile, sizeof(scene->musicFile), cJSON_GetObjectItemCaseSensitive(doc, "music"));

    if (!read_color(doc, "background", scene->name, &scene->hasBackground, scene->background) ||
        !read_color(doc, "ambient", scene->name, &scene->hasAmbient, scene->ambient))
        goto fail;

    const cJSON* entities = cJSON_GetObjectItemCaseSensitive(doc, "entities");
    int count = cJSON_IsArray(entities) ? cJSON_GetArraySize(entities) : 0;
    if (entities && !cJSON_IsArray(entities)) {
        fprintf(stderr, "[Opxium Scene] %s: \"entities\" must be a list\n", scene->name);
        goto fail;
    }
    if (count > 0) {
        scene->entities = calloc((size_t)count, sizeof(OPXSceneEntity));
        if (!scene->entities) goto fail;
    }
    for (int i = 0; i < count; i++) {
        const cJSON* item = cJSON_GetArrayItem(entities, i);
        const cJSON* type = cJSON_GetObjectItemCaseSensitive(item, "type");
        const cJSON* tile = cJSON_GetObjectItemCaseSensitive(item, "tile");
        if (!cJSON_IsString(type) || !type->valuestring[0] || strlen(type->valuestring) >= OPX_SCENE_TYPE_MAX ||
            !cJSON_IsArray(tile) || cJSON_GetArraySize(tile) != 2 ||
            !cJSON_IsNumber(cJSON_GetArrayItem(tile, 0)) || !cJSON_IsNumber(cJSON_GetArrayItem(tile, 1))) {
            fprintf(stderr, "[Opxium Scene] %s: entities[%d] needs a \"type\" and a \"tile\": [x, y]\n", scene->name, i);
            goto fail;
        }
        OPXSceneEntity* e = &scene->entities[i];
        copy_string(e->type, sizeof(e->type), type);
        e->tileX = (int)cJSON_GetArrayItem(tile, 0)->valuedouble;
        e->tileY = (int)cJSON_GetArrayItem(tile, 1)->valuedouble;
        const cJSON* z = cJSON_GetObjectItemCaseSensitive(item, "z");
        if (cJSON_IsNumber(z)) { e->hasZ = true; e->position.z = (float)z->valuedouble; }
        const cJSON* props = cJSON_GetObjectItemCaseSensitive(item, "props");
        e->props = cJSON_IsObject(props) ? (struct cJSON*)props : NULL;
        e->value = number_or(cJSON_GetObjectItemCaseSensitive(props, "value"), 0.0f);
        scene->entityCount++;
    }
    place_entities(scene, 1.0f, NULL);
    return true;

fail:
    opx_scene_free(scene, NULL);
    return false;
}

OPXSceneEntity* opx_scene_add(OPXScene* scene, const char* type, int tileX, int tileY) {
    if (!type || !*type || strlen(type) >= OPX_SCENE_TYPE_MAX) {
        fprintf(stderr, "[Opxium Scene] %s: \"%s\" is not a usable entity type\n", scene->name, type ? type : "");
        return NULL;
    }
    OPXSceneEntity* grown = realloc(scene->entities, sizeof(OPXSceneEntity) * (size_t)(scene->entityCount + 1));
    if (!grown) return NULL;
    scene->entities = grown;
    OPXSceneEntity* e = &scene->entities[scene->entityCount++];
    memset(e, 0, sizeof(*e));
    snprintf(e->type, sizeof(e->type), "%s", type);
    e->tileX = tileX;
    e->tileY = tileY;
    return e;
}

double opx_entity_prop_number(const OPXSceneEntity* entity, const char* name, double fallback) {
    if (!entity->props) return entity->value != 0.0f && strcmp(name, "value") == 0 ? entity->value : fallback;
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(entity->props, name);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

const char* opx_entity_prop_string(const OPXSceneEntity* entity, const char* name, const char* fallback) {
    if (!entity->props) return fallback;
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(entity->props, name);
    return cJSON_IsString(item) ? item->valuestring : fallback;
}

bool opx_spawn_register(OPXSpawnRegistry* registry, const char* type, OPXSpawnFn fn, void* userData) {
    if (!type || !*type || strlen(type) >= OPX_SCENE_TYPE_MAX || !fn) return false;
    for (int i = 0; i < registry->count; i++) {
        if (strcmp(registry->entries[i].type, type) == 0) {
            registry->entries[i].fn = fn;
            registry->entries[i].userData = userData;
            return true;
        }
    }
    if (registry->count >= OPX_SCENE_MAX_TYPES) return false;
    snprintf(registry->entries[registry->count].type, OPX_SCENE_TYPE_MAX, "%s", type);
    registry->entries[registry->count].fn = fn;
    registry->entries[registry->count].userData = userData;
    registry->count++;
    return true;
}

int opx_scene_spawn(OPXScene* scene, const OPXSpawnRegistry* registry, OpxiumEngine* engine, OPXWorld* world) {
    int created = 0;
    scene->firstSpawned = world->births + 1;   // every entity made from here on belongs to the scene

    for (int i = 0; i < scene->entityCount; i++) {
        const OPXSceneEntity* e = &scene->entities[i];
        const OPXSpawnRegistry* reg = registry;
        int found = -1;
        for (int k = 0; reg && k < reg->count; k++)
            if (strcmp(reg->entries[k].type, e->type) == 0) { found = k; break; }
        if (found < 0) {
            fprintf(stderr, "[Opxium Scene] %s: no spawner registered for \"%s\" (use opx_scene_register)\n",
                    scene->name, e->type);
            continue;
        }

        OPXSpawnContext ctx = {engine, world, scene, e, reg->entries[found].userData};
        reg->entries[found].fn(&ctx);
        created++;
    }
    scene->lastSpawned = world->births;
    return created;
}

// An id can belong to another entity by now, so the scene goes by when an entity was created
static bool destroy_spawned(OPXWorld* world, OPXEntity entity, void* userData) {
    const OPXScene* scene = userData;
    uint64_t birth = opx_entity_birth(world, entity);
    if (birth >= scene->firstSpawned && birth <= scene->lastSpawned) opx_entity_destroy(world, entity);
    return true;
}

void opx_scene_free(OPXScene* scene, OPXWorld* world) {
    if (world && scene->lastSpawned) opx_world_each(world, 0, destroy_spawned, scene);
    if (scene->hasMap) opx_tilemap_destroy(&scene->map);
    for (int i = 0; i < scene->layerCount; i++) opx_tilemap_destroy(&scene->layers[i]);
    free(scene->layers);
    free(scene->parts);
    free(scene->entities);
    if (scene->document) cJSON_Delete(scene->document);
    memset(scene, 0, sizeof(*scene));
    scene->music.id = OPX_INVALID_SOUND.id;
}

// ── Engine integration ────────────────────────────────────────────────────────

bool opx_scene_register(OpxiumEngine* engine, const char* type, OPXSpawnFn fn, void* userData) {
    return opx_spawn_register(&engine->spawnTypes, type, fn, userData);
}

void opx_scene_change(OpxiumEngine* engine, const char* name) {
    snprintf(engine->pendingScene, sizeof(engine->pendingScene), "%s", name ? name : "");
}

void opx_scene_restart(OpxiumEngine* engine) {
    if (engine->sceneLoaded) opx_scene_change(engine, engine->scene.name);
}

void opx_scene_draw(OpxiumEngine* engine) {
    const OPXScene* scene = &engine->scene;
    if (!engine->sceneLoaded || !scene->hasMap || !scene->hasTileset) return;
    OPXTileDrawOptions ground = opx_tile_draw_options();
    if (scene->mode == OPX_SCENE_ISOMETRIC) {   // walls sort with the characters
        ground.raisedLayer = OPX_LAYER_OBJECTS;
        ground.seen = engine->inSight;
        ground.seenCount = engine->inSightCount;
    }
    opx_tilemap_draw(&engine->sprites, &scene->map, &scene->tileset, &engine->camera, &ground);
    OPXTileDrawOptions over = ground;
    over.topsOnly = true;
    over.heightShade = 0;
    for (int i = 0; i < scene->layerCount; i++)
        opx_tilemap_draw(&engine->sprites, &scene->layers[i], &scene->tileset, &engine->camera, &over);
}

void opx_scene_keep_in_sight(OpxiumEngine* engine, Vec3 who) {
    if (engine->inSightCount < (int)(sizeof(engine->inSight) / sizeof(engine->inSight[0]))) engine->inSight[engine->inSightCount++] = who;
}

static char* read_in_scenes(const char* path, void* userData) {
    OpxiumEngine* engine = userData;
    return opx_project_read_file(&engine->project, OPX_DIR_SCENES, path, NULL);
}

// Reads a Tiled or LDtk map (see mapfile.h)
static bool read_map_file(OpxiumEngine* engine, OPXScene* next, const char* name, const char* file,
                          const char* text, const char* level) {
    OPXMapFileOptions options = {"scenes", read_in_scenes, engine};
    const char* dot = strrchr(file, '.');
    bool ok = dot && strcmp(dot, ".ldtk") == 0 ? opx_ldtk_parse(next, name, text, level, &options)
                                                : opx_tiled_parse(next, name, text, &options);
    if (ok) snprintf(next->sourceFile, sizeof(next->sourceFile), "%s", file);
    return ok;
}

// One picture with every tile the map draws, when they are not simply those of its first picture: that
// one's first, then the others in the order of their ids.
static bool join_tiles(OpxiumEngine* engine, OPXScene* next) {
    const int w = next->tileW, h = next->tileH, total = next->pictures[0].count + next->partCount, columns = 4096 / w < 64 ? 4096 / w : 64;
    if (columns < 1 || h < 1 || (total / columns + 1) * h > 8192) {
        fprintf(stderr, "[Opxium Scene] %s: too many different tiles to draw\n", next->name);
        return false;
    }
    const int width = columns * w, height = (total + columns - 1) / columns * h;
    unsigned char* all = calloc((size_t)width * (size_t)height, 4);
    unsigned char* one = malloc((size_t)w * (size_t)h * 4);
    bool ok = all && one;
    for (int p = 0; p < next->pictureCount && ok; p++) {
        const OPXTilePicture* pic = &next->pictures[p];
        char path[OPX_PATH_MAX];
        int pw = 0, ph = 0;
        unsigned char* pixels = opx_project_resolve(&engine->project, OPX_DIR_ASSETS, pic->file, path, sizeof(path)) ? opx_art_read_png(path, &pw, &ph) : NULL;
        if (!pixels) {
            fprintf(stderr, "[Opxium Scene] %s: cannot read assets/%s\n", next->name, pic->file);
            if (p == 0) ok = false;
            continue;
        }
        const OPXSpriteSheet sheet = opx_sheet_make_margin(pw, ph, pic->tileW, pic->tileH, pic->spacing, pic->margin);
        const int frames = opx_sheet_frame_count(&sheet);
        for (int id = 0; id < total; id++) {
            const OPXTilePart* part = id < next->pictures[0].count ? NULL : &next->parts[id - next->pictures[0].count];
            const int frame = part ? part->frame : id;
            if ((part ? part->picture : 0) != p || frame >= frames) continue;
            const OPXRect from = opx_sheet_frame(&sheet, frame);
            for (int y = 0; y < h; y++)   // as large as the tiles of the first picture
                for (int x = 0; x < w; x++)
                    memcpy(one + ((size_t)y * (size_t)w + (size_t)x) * 4,
                           pixels + ((size_t)((int)from.y + y * pic->tileH / h) * (size_t)pw + (size_t)((int)from.x + x * pic->tileW / w)) * 4, 4);
            opx_tile_copy(all + ((size_t)(id / columns * h) * (size_t)width + (size_t)(id % columns * w)) * 4, width, one, w, w, h, part ? part->flip : 0);
        }
        free(pixels);
    }
    if (ok) {
        OPXTextureHandle* t = &engine->joinedTiles;   // one for all levels, as there is one level at a time
        if (t->id == OPX_INVALID_TEXTURE.id) *t = opx_texture_create(&engine->sprites, width, height, all);
        else ok = opx_texture_replace(&engine->sprites, *t, width, height, all);
        ok = ok && t->id != OPX_INVALID_TEXTURE.id;
        next->tileset.texture = *t;
        next->tileset.sheet   = opx_sheet_make(width, height, w, h, 0);
        next->hasTileset = ok;
    }
    free(all);
    free(one);
    return ok;
}

// A scene from scenes/<name>.json, or a map from Tiled or LDtk, with its map and tiles. "world:Level_2"
// is the level Level_2 in a map with many levels.
static bool read_scene_file(OpxiumEngine* engine, OPXScene* next, const char* name) {
    char base[OPX_SCENE_NAME_MAX], file[OPX_SCENE_NAME_MAX + 8];
    snprintf(base, sizeof(base), "%s", name);
    char* colon = strchr(base, ':');
    const char* level = NULL;
    if (colon) { *colon = '\0'; level = colon + 1; }

    static const char* const kinds[] = {".json", ".tmj", ".ldtk", ".tmx"};
    char* text = NULL;
    for (int i = 0; i < 4 && !text; i++) {
        snprintf(file, sizeof(file), "%s%s", base, kinds[i]);
        text = opx_project_read_file(&engine->project, OPX_DIR_SCENES, file, NULL);
    }
    if (!text) {
        fprintf(stderr, "[Opxium Scene] No level called \"%s\": none is registered with opx_level_register, and "
                        "scenes/ has no %s.json, .tmj, .tmx or .ldtk\n", name, base);
        return false;
    }

    bool ok;
    bool fromEditor = strstr(file, ".ldtk") || opx_mapfile_is_tiled(text);
    if (fromEditor) ok = read_map_file(engine, next, name, file, text, level);
    else ok = opx_scene_parse(next, name, text) && opx_tilemap_load(&next->map, &engine->project, next->tilemapFile);
    free(text);
    if (!ok) return false;
    next->hasMap = true;

    if (next->partCount > 0) join_tiles(engine, next);
    else if (next->tilesetFile[0]) {
        OPXTileEffect effects[OPX_TILESET_MAX_EFFECTS];   // from the map; loading the picture clears them
        int effectCount = next->tileset.effectCount;
        memcpy(effects, next->tileset.effects, sizeof(effects));
        if (opx_assets_tileset(engine, next->tilesetFile, next->tileW, next->tileH, next->tileSpacing, &next->tileset)) {
            next->hasTileset = true;
            memcpy(next->tileset.effects, effects, sizeof(effects));
            next->tileset.effectCount = effectCount;
            int w, h;
            if (next->tileMargin > 0 && opx_texture_size(&engine->sprites, next->tileset.texture, &w, &h))
                next->tileset.sheet = opx_sheet_make_margin(w, h, next->tileW, next->tileH, next->tileSpacing, next->tileMargin);
        }
    }
    return true;
}

static bool load_scene(OpxiumEngine* engine, const char* name) {
    OPXScene* next = calloc(1, sizeof(OPXScene));
    if (!next) return false;

    // A level written in C comes before a file of the same name
    const OPXLevelEntry* level = opx_level_find(engine, name);
    if (level ? !opx_level_load(engine, next, level) : !read_scene_file(engine, next, name)) {
        opx_scene_free(next, NULL);
        free(next);
        return false;
    }
    place_entities(next, next->map.tileSize, &next->map);

    // The old scene goes only now that the new one has loaded
    if (engine->sceneLoaded) {
        if (engine->audio && engine->scene.music.id != OPX_INVALID_SOUND.id)
            opx_sound_stop(engine->audio, engine->scene.music);
        opx_scene_free(&engine->scene, &engine->ecs);
    }
    engine->scene = *next;
    free(next);
    engine->sceneLoaded = true;
    OPXScene* scene = &engine->scene;

    OPXCamera* cam = &engine->camera;
    cam->projection  = scene->mode == OPX_SCENE_TOPDOWN_25D ? OPX_PROJ_TOPDOWN_25D
                     : scene->mode == OPX_SCENE_ISOMETRIC   ? OPX_PROJ_ISO : OPX_PROJ_FLAT;
    cam->ground      = scene->mode == OPX_SCENE_ISOMETRIC ? &scene->map : NULL;
    if (scene->mode == OPX_SCENE_ISOMETRIC) {
        cam->isoTileW = scene->hasTileset ? (float)scene->tileset.sheet.cellW : scene->map.tileSize;
        cam->isoTileH = scene->diamondH > 0.0f ? scene->diamondH : cam->isoTileW * 0.5f;
    }
    opx_ambient(engine, scene->hasAmbient ? (uint32_t)scene->ambient[0] << 16 | (uint32_t)scene->ambient[1] << 8 | scene->ambient[2] : 0xFFFFFF);
    engine->inSightCount = 0;
    cam->zoom        = scene->zoom;
    cam->heightScale = scene->heightScale;
    cam->tileSize    = scene->map.tileSize;
    opxium_engine_set_clear_color(engine, scene->hasBackground ? scene->background[0] : 20,
                                  scene->hasBackground ? scene->background[1] : 20,
                                  scene->hasBackground ? scene->background[2] : 31);
    cam->position    = vec2(scene->map.width * scene->map.tileSize * 0.5f,
                            scene->map.height * scene->map.tileSize * 0.5f);

    if (scene->musicFile[0] && engine->audio) {
        scene->music = opx_assets_music(engine, scene->musicFile);
        if (scene->music.id != OPX_INVALID_SOUND.id) {
            opx_sound_set_looping(engine->audio, scene->music, true);
            opx_sound_play(engine->audio, scene->music);
        }
    }

    engine->sceneStamp = opx_assets_scene_stamp(engine);

    int spawned = opx_scene_spawn(scene, &engine->spawnTypes, engine, &engine->ecs);
    printf("[Opxium Scene] Loaded %s (%s, %dx%d tiles, %d entities)\n", scene->name,
           scene->mode == OPX_SCENE_TOPDOWN_25D ? "topdown25d" : scene->mode == OPX_SCENE_ISOMETRIC ? "isometric" : "sideview2d",
           scene->map.width, scene->map.height, spawned);
    return true;
}

void opx_scene_apply_pending(OpxiumEngine* engine) {
    if (!engine->pendingScene[0]) return;
    char name[OPX_SCENE_NAME_MAX];
    snprintf(name, sizeof(name), "%s", engine->pendingScene);
    engine->pendingScene[0] = '\0';
    load_scene(engine, name);
}
