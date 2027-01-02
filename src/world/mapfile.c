#include "opxium/mapfile.h"
#include "cJSON.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Maps from Tiled and LDtk. Both become the same thing: one tilemap that says what every cell is
// (its flags and height, put together from every layer) and draws the bottom layer of tiles, more
// tilemaps that draw the layers above it, and entities placed anywhere.

#define GID_MASK 0x0FFFFFFFu   // Tiled keeps flips and turns in the top four bits

// ── Names, paths and colours ──────────────────────────────────────────────────

// "One-Way", "one_way" and "oneway" are the same name
static void squash(const char* in, char* out, size_t capacity) {
    size_t n = 0;
    for (; in && *in && n + 1 < capacity; in++)
        if (*in != ' ' && *in != '_' && *in != '-') out[n++] = (char)tolower((unsigned char)*in);
    out[n] = '\0';
}

static bool one_of(const char* name, const char* const* list) {
    for (; *list; list++) if (strcmp(name, *list) == 0) return true;
    return false;
}

uint8_t opx_mapfile_flags_named(const char* name) {
    static const char* const blocked[] = {"blocked", "block", "solid", "wall", "walls", "collision", "collisions",
                                          "collide", "collides", "ground", NULL};
    static const char* const oneway[]  = {"oneway", "platform", "platforms", "jumpthrough", NULL};
    static const char* const hazard[]  = {"hazard", "hazards", "spike", "spikes", "damage", "deadly", "kill", "lava", NULL};
    static const char* const ladder[]  = {"ladder", "ladders", "climb", "climbable", NULL};
    char n[48];
    squash(name, n, sizeof(n));
    if (one_of(n, blocked)) return OPX_TILE_BLOCKED;
    if (one_of(n, oneway))  return OPX_TILE_ONEWAY;
    if (one_of(n, hazard))  return OPX_TILE_HAZARD;
    if (one_of(n, ladder))  return OPX_TILE_LADDER;
    return 0;
}

static uint8_t slope_named(const char* name) {
    char n[32];
    squash(name, n, sizeof(n));
    if (strcmp(n, "up") == 0)       return OPX_TILE_SLOPE_UP;
    if (strcmp(n, "down") == 0)     return OPX_TILE_SLOPE_DOWN;
    if (strcmp(n, "uplow") == 0)    return OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_LOW;
    if (strcmp(n, "uphigh") == 0)   return OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_HIGH;
    if (strcmp(n, "downlow") == 0)  return OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_LOW;
    if (strcmp(n, "downhigh") == 0) return OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH;
    return 0;
}

static bool is_collision_name(const char* name) {
    char n[48];
    squash(name, n, sizeof(n));
    return strcmp(n, "collision") == 0 || strcmp(n, "collisions") == 0 || strcmp(n, "solid") == 0 ||
           strcmp(n, "walls") == 0;
}

bool opx_mapfile_asset_path(const char* folder, const char* relative, char* out, size_t capacity) {
    if (!relative || !*relative) return false;
    char joined[1024];
    const char* assets = NULL;
    if (relative[0] == '/' || (relative[0] && relative[1] == ':')) {
        // A full path: keep what comes after its last assets folder
        for (const char* p = relative; (p = strstr(p, "assets/")) != NULL; p++)
            if (p == relative || p[-1] == '/' || p[-1] == '\\') assets = p;
        if (!assets) return false;
        snprintf(joined, sizeof(joined), "%s", assets);
    } else {
        snprintf(joined, sizeof(joined), "%s%s%s", folder && *folder ? folder : "", folder && *folder ? "/" : "", relative);
    }
    for (char* c = joined; *c; c++) if (*c == '\\') *c = '/';

    // Walk the parts, with ".." taking one back
    const char* parts[64];
    int count = 0;
    for (char* part = strtok(joined, "/"); part; part = strtok(NULL, "/")) {
        if (strcmp(part, ".") == 0 || !*part) continue;
        if (strcmp(part, "..") == 0) {
            if (count == 0) return false;   // above the project
            count--;
            continue;
        }
        if (count == 64) return false;
        parts[count++] = part;
    }
    if (count < 2 || strcmp(parts[0], "assets") != 0) return false;
    size_t n = 0;
    out[0] = '\0';
    for (int i = 1; i < count; i++) {
        int wrote = snprintf(out + n, capacity - n, "%s%s", i > 1 ? "/" : "", parts[i]);
        if (wrote < 0 || (size_t)wrote >= capacity - n) return false;
        n += (size_t)wrote;
    }
    return true;
}

// "#RRGGBB" or Tiled's "#AARRGGBB"
static bool parse_colour(const char* text, uint8_t rgb[3]) {
    if (!text || text[0] != '#') return false;
    size_t len = strlen(text + 1);
    if (len != 6 && len != 8) return false;
    unsigned long v = strtoul(text + 1, NULL, 16);
    rgb[0] = (uint8_t)(v >> 16);
    rgb[1] = (uint8_t)(v >> 8);
    rgb[2] = (uint8_t)v;
    return true;
}

// The folder part of a path, with its slash: "tilesets/a.tsj" -> "tilesets/"
static void folder_of(const char* path, char* out, size_t capacity) {
    const char* slash = strrchr(path, '/');
    size_t n = slash ? (size_t)(slash - path + 1) : 0;
    if (n >= capacity) n = capacity - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

// ── What both readers build ───────────────────────────────────────────────────

typedef struct {
    OPXScene*   scene;
    const char* name;
    const OPXMapFileOptions* options;
    OPXTilemap* draws;        // the drawn layers, bottom first
    int         drawCount;
    cJSON*      holder;       // owns the properties of the entities
    bool        warnedTileset, warnedFlip;
} Build;

static void complain(const Build* b, const char* format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "[Opxium Map] %s: ", b->name);
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}

static bool begin_map(Build* b, int width, int height, float tileSize) {
    if (width <= 0 || height <= 0 || tileSize <= 0.0f || width > 16384 || height > 16384) {
        complain(b, "the map has no size");
        return false;
    }
    if (!opx_tilemap_create(&b->scene->map, width, height, tileSize)) return false;
    b->scene->hasMap = true;
    opx_tilemap_fill(&b->scene->map, opx_tile(OPX_TILE_NONE, 0));
    b->holder = cJSON_CreateArray();
    b->scene->document = b->holder;
    return b->holder != NULL;
}

static OPXTilemap* add_draw_layer(Build* b) {
    OPXTilemap* grown = realloc(b->draws, sizeof(OPXTilemap) * (size_t)(b->drawCount + 1));
    if (!grown) return NULL;
    b->draws = grown;
    OPXTilemap* layer = &b->draws[b->drawCount];
    const OPXTilemap* map = &b->scene->map;
    if (!opx_tilemap_create(layer, map->width, map->height, map->tileSize)) return NULL;
    opx_tilemap_fill(layer, opx_tile(OPX_TILE_NONE, 0));
    b->drawCount++;
    return layer;
}

// What a cell is, from one more layer
static void mark(Build* b, int x, int y, uint8_t flags, int height) {
    OPXTile* t = opx_tilemap_at(&b->scene->map, x, y);
    if (!t) return;
    t->flags |= flags;
    if (height > t->height) t->height = (uint8_t)(height > 255 ? 255 : height);
}

// The bottom drawn layer draws with the map itself; the others become the scene's layers
static bool finish_map(Build* b) {
    OPXScene* scene = b->scene;
    int first = 0;
    while (first < b->drawCount && opx_tilemap_count(&b->draws[first], OPX_TILE_NONE) == b->draws[first].width * b->draws[first].height) {
        opx_tilemap_destroy(&b->draws[first]);   // nothing on it
        first++;
    }
    if (first < b->drawCount) {
        OPXTilemap* base = &b->draws[first];
        for (int i = 0; i < base->width * base->height; i++) scene->map.tiles[i].id = base->tiles[i].id;
        opx_tilemap_destroy(base);
        first++;
    }
    int more = b->drawCount - first;
    if (more > 0) {
        scene->layers = malloc(sizeof(OPXTilemap) * (size_t)more);
        if (!scene->layers) return false;
        for (int i = 0; i < more; i++) {
            OPXTilemap* layer = &b->draws[first + i];
            for (int k = 0; k < layer->width * layer->height; k++) layer->tiles[k].height = scene->map.tiles[k].height;
            scene->layers[i] = *layer;
        }
        scene->layerCount = more;
    }
    free(b->draws);
    b->draws = NULL;
    b->drawCount = 0;
    return true;
}

static void free_build(Build* b) {
    for (int i = 0; i < b->drawCount; i++) opx_tilemap_destroy(&b->draws[i]);
    free(b->draws);
    b->draws = NULL;
    b->drawCount = 0;
}

static OPXSceneEntity* add_entity(Build* b, const char* type, Vec2 position, cJSON* props) {
    if (!type || !*type) return NULL;
    const OPXTilemap* map = &b->scene->map;
    int tx = (int)floorf(position.x / map->tileSize), ty = (int)floorf(position.y / map->tileSize);
    OPXSceneEntity* e = opx_scene_add(b->scene, type, tx, ty);
    if (!e) {
        complain(b, "could not add \"%s\" (is its name longer than %d letters?)", type, OPX_SCENE_TYPE_MAX - 1);
        cJSON_Delete(props);
        return NULL;
    }
    e->position.x = position.x;
    e->position.y = position.y;
    e->hasPosition = true;
    if (props) {
        cJSON_AddItemToArray(b->holder, props);
        e->props = props;
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(props, "value");
        if (cJSON_IsNumber(value)) e->value = (float)value->valuedouble;
        const cJSON* z = cJSON_GetObjectItemCaseSensitive(props, "z");
        if (cJSON_IsNumber(z)) { e->hasZ = true; e->position.z = (float)z->valuedouble; }
    }
    return e;
}

// Settings that both editors give as named values
static void apply_setting(Build* b, const char* name, const cJSON* value) {
    OPXScene* scene = b->scene;
    if (strcmp(name, "mode") == 0 && cJSON_IsString(value)) {
        if (strcmp(value->valuestring, "topdown25d") == 0) scene->mode = OPX_SCENE_TOPDOWN_25D;
        else if (strcmp(value->valuestring, "sideview2d") == 0) scene->mode = OPX_SCENE_SIDEVIEW_2D;
        else if (strcmp(value->valuestring, "isometric") == 0) scene->mode = OPX_SCENE_ISOMETRIC;
        else complain(b, "mode must be \"topdown25d\", \"sideview2d\" or \"isometric\"");
    } else if (strcmp(name, "zoom") == 0 && cJSON_IsNumber(value) && value->valuedouble > 0) {
        scene->zoom = (float)value->valuedouble;
    } else if (strcmp(name, "heightScale") == 0 && cJSON_IsNumber(value)) {
        scene->heightScale = (float)value->valuedouble;
    } else if (strcmp(name, "music") == 0 && cJSON_IsString(value)) {
        snprintf(scene->musicFile, sizeof(scene->musicFile), "%s", value->valuestring);
    }
}

static bool set_tileset_picture(Build* b, const char* relativeToMap, int tileW, int tileH, int spacing, int margin) {
    OPXScene* scene = b->scene;
    const char* folder = b->options && b->options->folder ? b->options->folder : "scenes";
    if (!opx_mapfile_asset_path(folder, relativeToMap, scene->tilesetFile, sizeof(scene->tilesetFile))) {
        complain(b, "the tileset picture %s is not under assets/. Move it there, then choose it again in the editor",
                 relativeToMap);
        return false;
    }
    scene->tileW = tileW;
    scene->tileH = tileH;
    scene->tileSpacing = spacing;
    scene->tileMargin = margin;
    return true;
}

static void start_scene(OPXScene* scene, const char* name) {
    memset(scene, 0, sizeof(*scene));
    snprintf(scene->name, sizeof(scene->name), "%s", name ? name : "");
    scene->zoom = 1.0f;
    scene->heightScale = 8.0f;
    scene->tileW = scene->tileH = 16;
    scene->mode = OPX_SCENE_SIDEVIEW_2D;
    scene->music.id = OPX_INVALID_SOUND.id;
}

static char* read_beside(const Build* b, const char* path) {
    return b->options && b->options->read ? b->options->read(path, b->options->userData) : NULL;
}

// ── Tiled ─────────────────────────────────────────────────────────────────────

typedef struct {
    int          firstgid, count;
    uint8_t*     flags;
    uint8_t*     heights;
    bool*        said;        // the tile has flags of its own (on a collision layer it is not just solid)
    const char** classes;     // the tile's class, for tile objects without one
    bool         picture;     // drawn: the map's tileset picture
} TiledSet;

typedef struct {
    Build       b;
    TiledSet*   sets;
    int         setCount;
    cJSON*      docs[16];     // external tilesets, kept until the end
    int         docCount;
    float       objectScale;  // isometric maps measure objects in tile heights, the world in widths
} Tiled;

static const char* tiled_class(const cJSON* item) {
    const cJSON* c = cJSON_GetObjectItemCaseSensitive(item, "class");   // Tiled 1.9 and later
    if (!cJSON_IsString(c) || !c->valuestring[0]) c = cJSON_GetObjectItemCaseSensitive(item, "type");
    return cJSON_IsString(c) && c->valuestring[0] ? c->valuestring : NULL;
}

// Flags and height from a "properties" list (and a class)
static void tiled_what(const cJSON* item, uint8_t* flags, int* height, bool* collision) {
    const char* cls = tiled_class(item);
    if (cls) *flags |= opx_mapfile_flags_named(cls);
    const cJSON* prop;
    cJSON_ArrayForEach(prop, cJSON_GetObjectItemCaseSensitive(item, "properties")) {
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(prop, "name");
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(prop, "value");
        if (!cJSON_IsString(name)) continue;
        const char* n = name->valuestring;
        if (cJSON_IsTrue(value)) {
            if (collision && strcmp(n, "collision") == 0) *collision = true;
            else *flags |= opx_mapfile_flags_named(n);
        } else if (strcmp(n, "height") == 0 && cJSON_IsNumber(value)) {
            *height = (int)value->valuedouble;
        } else if (strcmp(n, "slope") == 0 && cJSON_IsString(value)) {
            *flags |= slope_named(value->valuestring);
        } else if (strcmp(n, "flags") == 0 && cJSON_IsNumber(value)) {
            *flags |= (uint8_t)value->valueint;
        }
    }
}

// A properties list as an object: [{"name":"speed","value":3}] -> {"speed":3}
static cJSON* tiled_props(const cJSON* item) {
    cJSON* out = cJSON_CreateObject();
    const cJSON* prop;
    cJSON_ArrayForEach(prop, cJSON_GetObjectItemCaseSensitive(item, "properties")) {
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(prop, "name");
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(prop, "value");
        if (cJSON_IsString(name) && value && !cJSON_HasObjectItem(out, name->valuestring))
            cJSON_AddItemToObject(out, name->valuestring, cJSON_Duplicate(value, true));
    }
    return out;
}

static const TiledSet* tiled_set_of(const Tiled* t, uint32_t gid) {
    const TiledSet* best = NULL;
    for (int i = 0; i < t->setCount; i++)
        if ((uint32_t)t->sets[i].firstgid <= gid && (!best || t->sets[i].firstgid > best->firstgid)) best = &t->sets[i];
    return best && gid < (uint32_t)(best->firstgid + best->count) ? best : NULL;
}

static bool tiled_read_set(Tiled* t, const cJSON* ref, bool* havePicture) {
    Build* b = &t->b;
    const cJSON* first = cJSON_GetObjectItemCaseSensitive(ref, "firstgid");
    const cJSON* source = cJSON_GetObjectItemCaseSensitive(ref, "source");
    const cJSON* set = ref;
    char folder[256] = "";
    if (cJSON_IsString(source)) {
        if (strstr(source->valuestring, ".tsx")) {
            complain(b, "the tileset %s is in Tiled's XML format. Export it as JSON (.tsj) and use that", source->valuestring);
            return false;
        }
        char* text = read_beside(b, source->valuestring);
        cJSON* doc = text ? cJSON_Parse(text) : NULL;
        free(text);
        if (!doc) {
            complain(b, "could not read the tileset %s", source->valuestring);
            return false;
        }
        if (t->docCount == 16) { cJSON_Delete(doc); complain(b, "too many tilesets"); return false; }
        t->docs[t->docCount++] = doc;
        set = doc;
        folder_of(source->valuestring, folder, sizeof(folder));
    }

    TiledSet* grown = realloc(t->sets, sizeof(TiledSet) * (size_t)(t->setCount + 1));
    if (!grown) return false;
    t->sets = grown;
    TiledSet* s = &t->sets[t->setCount++];
    memset(s, 0, sizeof(*s));
    s->firstgid = cJSON_IsNumber(first) ? first->valueint : 1;
    const cJSON* count = cJSON_GetObjectItemCaseSensitive(set, "tilecount");
    s->count = cJSON_IsNumber(count) ? count->valueint : 0;
    // Tiles may have ids past tilecount in image-collection sets
    const cJSON* tile;
    cJSON_ArrayForEach(tile, cJSON_GetObjectItemCaseSensitive(set, "tiles")) {
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(tile, "id");
        if (cJSON_IsNumber(id) && id->valueint + 1 > s->count) s->count = id->valueint + 1;
    }
    if (s->count > 0) {
        s->flags = calloc((size_t)s->count, 1);
        s->heights = calloc((size_t)s->count, 1);
        s->said = calloc((size_t)s->count, sizeof(bool));
        s->classes = calloc((size_t)s->count, sizeof(char*));
        if (!s->flags || !s->heights || !s->said || !s->classes) return false;
    }
    cJSON_ArrayForEach(tile, cJSON_GetObjectItemCaseSensitive(set, "tiles")) {
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(tile, "id");
        if (!cJSON_IsNumber(id) || id->valueint < 0 || id->valueint >= s->count) continue;
        int i = id->valueint;
        uint8_t flags = 0;
        int height = 0;
        tiled_what(tile, &flags, &height, NULL);
        s->flags[i] = flags;
        s->heights[i] = (uint8_t)(height < 0 ? 0 : height > 255 ? 255 : height);
        s->said[i] = flags != 0;
        s->classes[i] = tiled_class(tile);
    }

    const cJSON* image = cJSON_GetObjectItemCaseSensitive(set, "image");
    if (!cJSON_IsString(image) || *havePicture) return true;   // a set of separate pictures, or not the first
    *havePicture = true;
    s->picture = true;

    char path[512];
    snprintf(path, sizeof(path), "%s%s", folder, image->valuestring);
    const cJSON* tw = cJSON_GetObjectItemCaseSensitive(set, "tilewidth");
    const cJSON* th = cJSON_GetObjectItemCaseSensitive(set, "tileheight");
    const cJSON* spacing = cJSON_GetObjectItemCaseSensitive(set, "spacing");
    const cJSON* margin = cJSON_GetObjectItemCaseSensitive(set, "margin");
    if (!set_tileset_picture(b, path, cJSON_IsNumber(tw) ? tw->valueint : 16, cJSON_IsNumber(th) ? th->valueint : 16,
                             cJSON_IsNumber(spacing) ? spacing->valueint : 0, cJSON_IsNumber(margin) ? margin->valueint : 0))
        return false;

    // Animated tiles: frames that follow one another become a moving tile
    cJSON_ArrayForEach(tile, cJSON_GetObjectItemCaseSensitive(set, "tiles")) {
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(tile, "id");
        const cJSON* anim = cJSON_GetObjectItemCaseSensitive(tile, "animation");
        int frames = cJSON_GetArraySize(anim);
        if (!cJSON_IsNumber(id) || frames < 2) continue;
        bool inOrder = true;
        for (int k = 0; k < frames && inOrder; k++) {
            const cJSON* f = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(anim, k), "tileid");
            inOrder = cJSON_IsNumber(f) && f->valueint == id->valueint + k;
        }
        const cJSON* duration = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(anim, 0), "duration");
        if (!inOrder) {
            complain(b, "tile %d: only animations whose frames come one after another in the tileset can play", id->valueint);
            continue;
        }
        OPXTileset* ts = &b->scene->tileset;
        if (ts->effectCount == OPX_TILESET_MAX_EFFECTS) continue;
        ts->effects[ts->effectCount++] = (OPXTileEffect){
            .id = (uint16_t)id->valueint, .frames = frames,
            .fps = cJSON_IsNumber(duration) && duration->valuedouble > 0 ? 1000.0f / (float)duration->valuedouble : 4.0f};
    }
    return true;
}

static bool tiled_layer_data(Tiled* t, const cJSON* layer, int count, uint32_t* out) {
    Build* b = &t->b;
    const cJSON* data = cJSON_GetObjectItemCaseSensitive(layer, "data");
    const cJSON* compression = cJSON_GetObjectItemCaseSensitive(layer, "compression");
    if (cJSON_IsString(compression) && compression->valuestring[0]) {
        complain(b, "a tile layer is compressed (%s). In Tiled's map properties set Tile Layer Format to CSV",
                 compression->valuestring);
        return false;
    }
    if (cJSON_IsArray(data)) {
        if (cJSON_GetArraySize(data) != count) { complain(b, "a tile layer has the wrong number of tiles"); return false; }
        int i = 0;
        const cJSON* gid;
        cJSON_ArrayForEach(gid, data) out[i++] = cJSON_IsNumber(gid) ? (uint32_t)gid->valuedouble : 0;
        return true;
    }
    if (cJSON_IsString(data)) {   // Base64: four bytes a tile, little end first
        static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        size_t want = (size_t)count * 4, have = 0;
        unsigned char* bytes = calloc(want + 3, 1);
        if (!bytes) return false;
        uint32_t acc = 0;
        int bits = 0;
        for (const char* c = data->valuestring; *c && have < want; c++) {
            const char* at = strchr(alphabet, *c);
            if (!at || !*c) continue;   // '=', spaces and line breaks
            acc = (acc << 6) | (uint32_t)(at - alphabet);
            bits += 6;
            if (bits >= 8) { bits -= 8; bytes[have++] = (unsigned char)(acc >> bits); }
        }
        bool ok = have == want;
        for (int i = 0; ok && i < count; i++)
            out[i] = bytes[i * 4] | (uint32_t)bytes[i * 4 + 1] << 8 | (uint32_t)bytes[i * 4 + 2] << 16 | (uint32_t)bytes[i * 4 + 3] << 24;
        free(bytes);
        if (!ok) complain(b, "a tile layer's Base64 data is too short");
        return ok;
    }
    complain(b, "a tile layer has no data");
    return false;
}

static bool tiled_layers(Tiled* t, const cJSON* layers, bool parentCollision, Vec2 offset);

static bool tiled_tile_layer(Tiled* t, const cJSON* layer, bool collision) {
    Build* b = &t->b;
    const OPXTilemap* map = &b->scene->map;
    const cJSON* w = cJSON_GetObjectItemCaseSensitive(layer, "width");
    const cJSON* h = cJSON_GetObjectItemCaseSensitive(layer, "height");
    int lw = cJSON_IsNumber(w) ? w->valueint : map->width, lh = cJSON_IsNumber(h) ? h->valueint : map->height;
    if (lw <= 0 || lh <= 0) return true;
    uint32_t* gids = malloc(sizeof(uint32_t) * (size_t)lw * (size_t)lh);
    if (!gids) return false;
    if (!tiled_layer_data(t, layer, lw * lh, gids)) { free(gids); return false; }

    uint8_t layerFlags = 0;
    int layerHeight = 0;
    tiled_what(layer, &layerFlags, &layerHeight, &collision);
    const cJSON* name = cJSON_GetObjectItemCaseSensitive(layer, "name");
    if (cJSON_IsString(name) && is_collision_name(name->valuestring)) collision = true;
    const cJSON* visible = cJSON_GetObjectItemCaseSensitive(layer, "visible");
    bool drawn = !collision && !cJSON_IsFalse(visible);
    OPXTilemap* draw = drawn ? add_draw_layer(b) : NULL;
    if (drawn && !draw) { free(gids); return false; }

    for (int y = 0; y < lh; y++)
        for (int x = 0; x < lw; x++) {
            uint32_t raw = gids[y * lw + x], gid = raw & GID_MASK;
            if (gid == 0) continue;
            if (raw != gid && !b->warnedFlip) {
                complain(b, "flipped or turned tiles are drawn the way they are in the tileset");
                b->warnedFlip = true;
            }
            const TiledSet* set = tiled_set_of(t, gid);
            int local = set ? (int)(gid - (uint32_t)set->firstgid) : -1;
            uint8_t flags = layerFlags;
            int height = layerHeight;
            bool said = false;
            if (set && local < set->count) {
                flags |= set->flags[local];
                if (set->heights[local] > height) height = set->heights[local];
                said = set->said[local];
            }
            if (collision && !said && !layerFlags) flags |= OPX_TILE_BLOCKED;
            mark(b, x, y, flags, height);
            if (!draw) continue;
            if (set && set->picture) {
                OPXTile* cell = opx_tilemap_at(draw, x, y);
                if (cell) cell->id = (uint16_t)local;
            } else if (!b->warnedTileset) {
                complain(b, "tiles from a second tileset are not drawn: put every tile the map draws in one tileset picture");
                b->warnedTileset = true;
            }
        }
    free(gids);
    return true;
}

static void tiled_object(Tiled* t, const cJSON* object, Vec2 offset) {
    Build* b = &t->b;
    const cJSON* gidItem = cJSON_GetObjectItemCaseSensitive(object, "gid");
    uint32_t gid = cJSON_IsNumber(gidItem) ? (uint32_t)gidItem->valuedouble & GID_MASK : 0;
    const char* type = tiled_class(object);
    if (!type && gid) {   // a tile placed as an object: its class in the tileset
        const TiledSet* set = tiled_set_of(t, gid);
        int local = set ? (int)(gid - (uint32_t)set->firstgid) : -1;
        if (set && local >= 0 && local < set->count) type = set->classes[local];
    }
    const cJSON* nameItem = cJSON_GetObjectItemCaseSensitive(object, "name");
    const char* name = cJSON_IsString(nameItem) && nameItem->valuestring[0] ? nameItem->valuestring : NULL;
    if (!type) type = name;
    if (!type) {
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(object, "id");
        complain(b, "object %d has no class or name, so nothing knows what to make of it", cJSON_IsNumber(id) ? id->valueint : -1);
        return;
    }

    float x = (float)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, "x"));
    float y = (float)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, "y"));
    const cJSON* wi = cJSON_GetObjectItemCaseSensitive(object, "width");
    const cJSON* hi = cJSON_GetObjectItemCaseSensitive(object, "height");
    float w = cJSON_IsNumber(wi) ? (float)wi->valuedouble : 0.0f, h = cJSON_IsNumber(hi) ? (float)hi->valuedouble : 0.0f;
    x *= t->objectScale; y *= t->objectScale;
    if (!gid) { w *= t->objectScale; h *= t->objectScale; }
    // A tile object hangs from its bottom left corner; everything else from its top left
    Vec2 centre = gid ? vec2(x + w * 0.5f, y - h * 0.5f) : vec2(x + w * 0.5f, y + h * 0.5f);

    if (gid && b->scene->mode == OPX_SCENE_ISOMETRIC) {   // ...or from the bottom point of a diamond
        const float half = b->scene->map.tileSize * 0.5f;
        centre = vec2(x - half, y - half);
    }
    cJSON* props = tiled_props(object);
    if (name && !cJSON_HasObjectItem(props, "name")) cJSON_AddStringToObject(props, "name", name);
    if (w > 0 && !cJSON_HasObjectItem(props, "width")) cJSON_AddNumberToObject(props, "width", w);
    if (h > 0 && !cJSON_HasObjectItem(props, "height")) cJSON_AddNumberToObject(props, "height", h);
    add_entity(b, type, vec2_add(centre, offset), props);
}

static bool tiled_layers(Tiled* t, const cJSON* layers, bool parentCollision, Vec2 offset) {
    const cJSON* layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON* type = cJSON_GetObjectItemCaseSensitive(layer, "type");
        if (!cJSON_IsString(type)) continue;
        Vec2 here = vec2_add(offset, vec2((float)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(layer, "offsetx")),
                                          (float)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(layer, "offsety"))));
        if (isnan(here.x)) here.x = offset.x;
        if (isnan(here.y)) here.y = offset.y;
        if (strcmp(type->valuestring, "tilelayer") == 0) {
            if (!tiled_tile_layer(t, layer, parentCollision)) return false;
        } else if (strcmp(type->valuestring, "objectgroup") == 0) {
            const cJSON* object;
            cJSON_ArrayForEach(object, cJSON_GetObjectItemCaseSensitive(layer, "objects")) tiled_object(t, object, here);
        } else if (strcmp(type->valuestring, "group") == 0) {
            bool collision = parentCollision;
            uint8_t ignored = 0;
            int ignoredHeight = 0;
            tiled_what(layer, &ignored, &ignoredHeight, &collision);
            const cJSON* name = cJSON_GetObjectItemCaseSensitive(layer, "name");
            if (cJSON_IsString(name) && is_collision_name(name->valuestring)) collision = true;
            if (!tiled_layers(t, cJSON_GetObjectItemCaseSensitive(layer, "layers"), collision, here)) return false;
        }
    }
    return true;
}

bool opx_mapfile_is_tiled(const char* json) {
    return json && strstr(json, "\"orientation\"") && strstr(json, "\"layers\"") && strstr(json, "\"tilewidth\"");
}

bool opx_tiled_parse(OPXScene* scene, const char* name, const char* json, const OPXMapFileOptions* options) {
    start_scene(scene, name);
    Tiled t = {.b = {.scene = scene, .name = scene->name, .options = options}};
    Build* b = &t.b;
    cJSON* doc = cJSON_Parse(json);
    if (!doc) { complain(b, "not valid JSON"); return false; }
    bool ok = false;

    const cJSON* orientation = cJSON_GetObjectItemCaseSensitive(doc, "orientation");
    const cJSON* infinite = cJSON_GetObjectItemCaseSensitive(doc, "infinite");
    const cJSON* w = cJSON_GetObjectItemCaseSensitive(doc, "width");
    const cJSON* h = cJSON_GetObjectItemCaseSensitive(doc, "height");
    const cJSON* tw = cJSON_GetObjectItemCaseSensitive(doc, "tilewidth");
    const cJSON* th = cJSON_GetObjectItemCaseSensitive(doc, "tileheight");
    if (cJSON_IsTrue(infinite)) {
        complain(b, "infinite maps cannot be read. Untick Infinite in the map's properties");
        goto done;
    }
    const bool iso = cJSON_IsString(orientation) && strcmp(orientation->valuestring, "isometric") == 0;
    if (iso) scene->mode = OPX_SCENE_ISOMETRIC;
    else if (cJSON_IsString(orientation) && strcmp(orientation->valuestring, "orthogonal") != 0)
        complain(b, "only orthogonal and isometric maps are supported; this %s one is read as if it were", orientation->valuestring);
    if (!cJSON_IsNumber(w) || !cJSON_IsNumber(h) || !cJSON_IsNumber(tw)) { complain(b, "not a Tiled map"); goto done; }
    t.objectScale = 1.0f;
    if (iso && cJSON_IsNumber(th) && th->valueint > 0) {
        scene->diamondH = (float)th->valuedouble;
        scene->heightScale = scene->diamondH * 0.5f;
        t.objectScale = (float)(tw->valuedouble / th->valuedouble);
    } else if (cJSON_IsNumber(th) && th->valueint != tw->valueint)
        complain(b, "tiles are %dx%d; Opxium uses square tiles, %d wide", tw->valueint, th->valueint, tw->valueint);
    if (!begin_map(b, w->valueint, h->valueint, (float)tw->valuedouble)) goto done;

    bool havePicture = false;
    const cJSON* set;
    cJSON_ArrayForEach(set, cJSON_GetObjectItemCaseSensitive(doc, "tilesets"))
        if (!tiled_read_set(&t, set, &havePicture)) goto done;
    if (!havePicture && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(doc, "tilesets")) > 0)
        complain(b, "no tileset is one picture cut into tiles, so no tiles are drawn");

    const cJSON* colour = cJSON_GetObjectItemCaseSensitive(doc, "backgroundcolor");
    if (cJSON_IsString(colour)) scene->hasBackground = parse_colour(colour->valuestring, scene->background);
    const cJSON* prop;
    cJSON_ArrayForEach(prop, cJSON_GetObjectItemCaseSensitive(doc, "properties")) {
        const cJSON* n = cJSON_GetObjectItemCaseSensitive(prop, "name");
        if (cJSON_IsString(n)) apply_setting(b, n->valuestring, cJSON_GetObjectItemCaseSensitive(prop, "value"));
    }

    if (!tiled_layers(&t, cJSON_GetObjectItemCaseSensitive(doc, "layers"), false, vec2_zero())) goto done;
    ok = finish_map(b);

done:
    free_build(b);
    for (int i = 0; i < t.setCount; i++) {
        free(t.sets[i].flags);
        free(t.sets[i].heights);
        free(t.sets[i].said);
        free(t.sets[i].classes);
    }
    free(t.sets);
    for (int i = 0; i < t.docCount; i++) cJSON_Delete(t.docs[i]);
    cJSON_Delete(doc);
    if (!ok) opx_scene_free(scene, NULL);
    return ok;
}

// ── LDtk ──────────────────────────────────────────────────────────────────────

static int number_of(const cJSON* item, const char* key, int fallback) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(item, key);
    return cJSON_IsNumber(v) ? v->valueint : fallback;
}

static const cJSON* find_by_uid(const cJSON* list, int uid) {
    const cJSON* item;
    cJSON_ArrayForEach(item, list) if (number_of(item, "uid", -1) == uid) return item;
    return NULL;
}

typedef struct {
    Build        b;
    const cJSON* defs;
    int          pictureUid;   // the tileset that is drawn; -1 until one is seen
    int          grid;
} Ldtk;

// The flags each tile of a tileset has from its enum tags
static uint8_t ldtk_tile_flags(const cJSON* tileset, int tile) {
    uint8_t flags = 0;
    const cJSON* tag;
    cJSON_ArrayForEach(tag, cJSON_GetObjectItemCaseSensitive(tileset, "enumTags")) {
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(tag, "enumValueId");
        uint8_t f = cJSON_IsString(value) ? opx_mapfile_flags_named(value->valuestring) : 0;
        if (!f) continue;
        const cJSON* id;
        cJSON_ArrayForEach(id, cJSON_GetObjectItemCaseSensitive(tag, "tileIds"))
            if (cJSON_IsNumber(id) && id->valueint == tile) flags |= f;
    }
    return flags;
}

static bool ldtk_use_tileset(Ldtk* l, int uid) {
    if (l->pictureUid == uid) return true;
    if (l->pictureUid >= 0) {
        if (!l->b.warnedTileset) {
            complain(&l->b, "tiles from a second tileset are not drawn: put every tile the level draws in one tileset");
            l->b.warnedTileset = true;
        }
        return false;
    }
    const cJSON* ts = find_by_uid(cJSON_GetObjectItemCaseSensitive(l->defs, "tilesets"), uid);
    const cJSON* path = cJSON_GetObjectItemCaseSensitive(ts, "relPath");
    if (!cJSON_IsString(path)) {
        complain(&l->b, "a tileset has no picture");
        return false;
    }
    int size = number_of(ts, "tileGridSize", l->grid);
    if (size != l->grid) complain(&l->b, "the tileset's tiles are %d pixels but the grid is %d", size, l->grid);
    if (!set_tileset_picture(&l->b, path->valuestring, size, size, number_of(ts, "spacing", 0), number_of(ts, "padding", 0)))
        return false;
    l->pictureUid = uid;
    return true;
}

static bool ldtk_tiles(Ldtk* l, const cJSON* layer, const cJSON* tiles, Vec2 offset) {
    if (cJSON_GetArraySize(tiles) == 0) return true;
    int uid = number_of(layer, "__tilesetDefUid", -1);
    const cJSON* tileset = find_by_uid(cJSON_GetObjectItemCaseSensitive(l->defs, "tilesets"), uid);
    bool drawn = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(layer, "visible")) && uid >= 0 && ldtk_use_tileset(l, uid);
    OPXTilemap* draw = drawn ? add_draw_layer(&l->b) : NULL;
    if (drawn && !draw) return false;
    const cJSON* tile;
    cJSON_ArrayForEach(tile, tiles) {
        const cJSON* px = cJSON_GetObjectItemCaseSensitive(tile, "px");
        int id = number_of(tile, "t", -1);
        if (cJSON_GetArraySize(px) != 2 || id < 0) continue;
        int x = (int)floorf(((float)cJSON_GetArrayItem(px, 0)->valuedouble + offset.x) / (float)l->grid);
        int y = (int)floorf(((float)cJSON_GetArrayItem(px, 1)->valuedouble + offset.y) / (float)l->grid);
        if (number_of(tile, "f", 0) != 0 && !l->b.warnedFlip) {
            complain(&l->b, "flipped tiles are drawn the way they are in the tileset");
            l->b.warnedFlip = true;
        }
        uint8_t flags = tileset ? ldtk_tile_flags(tileset, id) : 0;
        if (flags) mark(&l->b, x, y, flags, 0);
        OPXTile* cell = draw ? opx_tilemap_at(draw, x, y) : NULL;
        if (cell) cell->id = (uint16_t)id;
    }
    return true;
}

static void ldtk_intgrid(Ldtk* l, const cJSON* layer) {
    const cJSON* def = find_by_uid(cJSON_GetObjectItemCaseSensitive(l->defs, "layers"), number_of(layer, "layerDefUid", -1));
    const cJSON* name = cJSON_GetObjectItemCaseSensitive(layer, "__identifier");
    bool collision = cJSON_IsString(name) && is_collision_name(name->valuestring);
    int cw = number_of(layer, "__cWid", 0);
    int ox = number_of(layer, "__pxTotalOffsetX", 0) / l->grid, oy = number_of(layer, "__pxTotalOffsetY", 0) / l->grid;
    int i = 0;
    const cJSON* v;
    cJSON_ArrayForEach(v, cJSON_GetObjectItemCaseSensitive(layer, "intGridCsv")) {
        int value = cJSON_IsNumber(v) ? v->valueint : 0;
        int x = cw > 0 ? i % cw : 0, y = cw > 0 ? i / cw : 0;
        i++;
        if (value <= 0) continue;
        uint8_t flags = 0;
        const cJSON* known;
        cJSON_ArrayForEach(known, cJSON_GetObjectItemCaseSensitive(def, "intGridValues")) {
            if (number_of(known, "value", -1) != value) continue;
            const cJSON* id = cJSON_GetObjectItemCaseSensitive(known, "identifier");
            if (cJSON_IsString(id)) flags = opx_mapfile_flags_named(id->valuestring);
        }
        if (!flags && collision) flags = OPX_TILE_BLOCKED;
        mark(&l->b, x + ox, y + oy, flags, 0);
    }
}

// A field's value as JSON: numbers, words and true/false as they are, anything else copied whole
static cJSON* ldtk_fields(const cJSON* owner) {
    cJSON* out = cJSON_CreateObject();
    const cJSON* field;
    cJSON_ArrayForEach(field, cJSON_GetObjectItemCaseSensitive(owner, "fieldInstances")) {
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(field, "__identifier");
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(field, "__value");
        if (cJSON_IsString(name) && value && !cJSON_IsNull(value) && !cJSON_HasObjectItem(out, name->valuestring))
            cJSON_AddItemToObject(out, name->valuestring, cJSON_Duplicate(value, true));
    }
    return out;
}

static void ldtk_entities(Ldtk* l, const cJSON* layer, Vec2 offset) {
    const cJSON* e;
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(layer, "entityInstances")) {
        const cJSON* type = cJSON_GetObjectItemCaseSensitive(e, "__identifier");
        const cJSON* px = cJSON_GetObjectItemCaseSensitive(e, "px");
        const cJSON* pivot = cJSON_GetObjectItemCaseSensitive(e, "__pivot");
        if (!cJSON_IsString(type) || cJSON_GetArraySize(px) != 2) continue;
        float w = (float)number_of(e, "width", 0), h = (float)number_of(e, "height", 0);
        float pvx = cJSON_GetArraySize(pivot) == 2 ? (float)cJSON_GetArrayItem(pivot, 0)->valuedouble : 0.5f;
        float pvy = cJSON_GetArraySize(pivot) == 2 ? (float)cJSON_GetArrayItem(pivot, 1)->valuedouble : 0.5f;
        // px is where its pivot is; the middle is from there
        Vec2 centre = vec2((float)cJSON_GetArrayItem(px, 0)->valuedouble + (0.5f - pvx) * w + offset.x,
                           (float)cJSON_GetArrayItem(px, 1)->valuedouble + (0.5f - pvy) * h + offset.y);
        cJSON* props = ldtk_fields(e);
        if (w > 0 && !cJSON_HasObjectItem(props, "width")) cJSON_AddNumberToObject(props, "width", w);
        if (h > 0 && !cJSON_HasObjectItem(props, "height")) cJSON_AddNumberToObject(props, "height", h);
        add_entity(&l->b, type->valuestring, centre, props);
    }
}

bool opx_ldtk_parse(OPXScene* scene, const char* name, const char* json, const char* levelName,
                    const OPXMapFileOptions* options) {
    start_scene(scene, name);
    Ldtk l = {.b = {.scene = scene, .name = scene->name, .options = options}, .pictureUid = -1};
    Build* b = &l.b;
    cJSON* doc = cJSON_Parse(json);
    cJSON* external = NULL;
    bool ok = false;
    if (!doc) { complain(b, "not valid JSON"); return false; }
    l.defs = cJSON_GetObjectItemCaseSensitive(doc, "defs");

    const cJSON* level = NULL, *each;
    cJSON_ArrayForEach(each, cJSON_GetObjectItemCaseSensitive(doc, "levels")) {
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(each, "identifier");
        if (!levelName || !*levelName || (cJSON_IsString(id) && strcmp(id->valuestring, levelName) == 0)) { level = each; break; }
    }
    if (!level) {
        complain(b, levelName ? "there is no level called %s" : "there are no levels", levelName);
        goto done;
    }
    if (!cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(level, "layerInstances"))) {   // saved in a file of its own
        const cJSON* path = cJSON_GetObjectItemCaseSensitive(level, "externalRelPath");
        char* text = cJSON_IsString(path) ? read_beside(b, path->valuestring) : NULL;
        external = text ? cJSON_Parse(text) : NULL;
        free(text);
        if (!external) { complain(b, "could not read the level's own file"); goto done; }
        level = external;
    }

    l.grid = number_of(doc, "defaultGridSize", 16);
    cJSON_ArrayForEach(each, cJSON_GetObjectItemCaseSensitive(level, "layerInstances")) {
        const cJSON* type = cJSON_GetObjectItemCaseSensitive(each, "__type");
        if (cJSON_IsString(type) && strcmp(type->valuestring, "Entities") != 0) { l.grid = number_of(each, "__gridSize", l.grid); break; }
    }
    if (l.grid <= 0) { complain(b, "the grid has no size"); goto done; }
    int pxW = number_of(level, "pxWid", 0), pxH = number_of(level, "pxHei", 0);
    if (!begin_map(b, (pxW + l.grid - 1) / l.grid, (pxH + l.grid - 1) / l.grid, (float)l.grid)) goto done;

    const cJSON* colour = cJSON_GetObjectItemCaseSensitive(level, "__bgColor");
    if (!cJSON_IsString(colour)) colour = cJSON_GetObjectItemCaseSensitive(doc, "bgColor");
    if (cJSON_IsString(colour)) scene->hasBackground = parse_colour(colour->valuestring, scene->background);
    cJSON* fields = ldtk_fields(level);
    const cJSON* field;
    cJSON_ArrayForEach(field, fields) apply_setting(b, field->string, field);
    cJSON_Delete(fields);

    // The first layer in the file is the top one
    const cJSON* layers = cJSON_GetObjectItemCaseSensitive(level, "layerInstances");
    for (int i = cJSON_GetArraySize(layers) - 1; i >= 0; i--) {
        const cJSON* layer = cJSON_GetArrayItem(layers, i);
        const cJSON* type = cJSON_GetObjectItemCaseSensitive(layer, "__type");
        if (!cJSON_IsString(type)) continue;
        Vec2 offset = vec2((float)number_of(layer, "__pxTotalOffsetX", 0), (float)number_of(layer, "__pxTotalOffsetY", 0));
        if (strcmp(type->valuestring, "IntGrid") == 0) ldtk_intgrid(&l, layer);
        if (strcmp(type->valuestring, "Entities") == 0) ldtk_entities(&l, layer, offset);
        if (!ldtk_tiles(&l, layer, cJSON_GetObjectItemCaseSensitive(layer, "gridTiles"), offset)) goto done;
        if (!ldtk_tiles(&l, layer, cJSON_GetObjectItemCaseSensitive(layer, "autoLayerTiles"), offset)) goto done;
    }
    ok = finish_map(b);

done:
    free_build(b);
    cJSON_Delete(external);
    cJSON_Delete(doc);
    if (!ok) opx_scene_free(scene, NULL);
    return ok;
}
