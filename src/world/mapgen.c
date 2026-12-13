#include "opxium/mapgen.h"
#include "noise.h"
#include <stdlib.h>
#include <string.h>

static const int DX4[4] = {1, -1, 0, 0};
static const int DY4[4] = {0, 0, 1, -1};

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void set_tile(OPXTilemap* map, int x, int y, bool wall, const OPXMapTiles* tiles) {
    OPXTile* t = opx_tilemap_at(map, x, y);
    if (!t) return;
    t->id     = wall ? tiles->wallId : tiles->floorId;
    t->height = wall ? tiles->wallHeight : 0;
    t->flags  = wall ? OPX_TILE_BLOCKED : 0;
}

// ── Caves ─────────────────────────────────────────────────────────────────────

OPXCaveParams opx_cave_default_params(void) {
    return (OPXCaveParams){.seed = 1, .fill = 0.45f, .smoothing = 5,
                           .tiles = {.floorId = 0, .wallId = 1, .wallHeight = 1}};
}

static int walls_around(const uint8_t* wall, int w, int h, int x, int y) {
    int count = 0;
    for (int j = y - 1; j <= y + 1; j++)
        for (int i = x - 1; i <= x + 1; i++)
            if (i < 0 || j < 0 || i >= w || j >= h || wall[j * w + i]) count++;
    return count;   // includes the tile itself
}

// Labels the open region containing `start` and returns its size. `queue` needs room for every tile.
static int flood(const uint8_t* wall, int* label, int* queue, int w, int h, int start, int id) {
    int head = 0, tail = 0;
    queue[tail++] = start;
    label[start] = id;
    while (head < tail) {
        int n = queue[head++], x = n % w, y = n / w;
        for (int d = 0; d < 4; d++) {
            int i = x + DX4[d], j = y + DY4[d];
            if (i < 0 || j < 0 || i >= w || j >= h) continue;
            int m = j * w + i;
            if (wall[m] || label[m]) continue;
            label[m] = id;
            queue[tail++] = m;
        }
    }
    return tail;
}

int opx_cave_generate(OPXTilemap* map, const OPXCaveParams* params) {
    OPXCaveParams p = params ? *params : opx_cave_default_params();
    const int w = map->width, h = map->height, n = w * h;
    uint8_t* wall  = malloc((size_t)n);
    uint8_t* next  = malloc((size_t)n);
    int*     label = calloc((size_t)n, sizeof(int));
    int*     queue = malloc((size_t)n * sizeof(int));
    int best = 0, bestSize = 0;
    if (!wall || !next || !label || !queue) goto done;

    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            wall[y * w + x] = x == 0 || y == 0 || x == w - 1 || y == h - 1 ||
                              opx_noise_lattice(x, y, p.seed) < p.fill;

    // Each tile becomes what most of its neighbours are, which turns static into rounded caves
    for (int pass = 0; pass < p.smoothing; pass++) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                next[y * w + x] = walls_around(wall, w, h, x, y) >= 5 || x == 0 || y == 0 || x == w - 1 || y == h - 1;
        uint8_t* tmp = wall; wall = next; next = tmp;
    }

    // Keep only the biggest cave so every floor tile can be reached
    for (int i = 0, id = 1; i < n; i++) {
        if (wall[i] || label[i]) continue;
        int size = flood(wall, label, queue, w, h, i, id);
        if (size > bestSize) { bestSize = size; best = id; }
        id++;
    }
    for (int i = 0; i < n; i++)
        set_tile(map, i % w, i / w, wall[i] || label[i] != best, &p.tiles);

done:
    free(wall);
    free(next);
    free(label);
    free(queue);
    return bestSize;
}

// ── Rooms ─────────────────────────────────────────────────────────────────────

OPXRoomParams opx_rooms_default_params(void) {
    return (OPXRoomParams){.seed = 1, .attempts = 40, .minSize = 4, .maxSize = 10, .corridorWidth = 1,
                           .tiles = {.floorId = 0, .wallId = 1, .wallHeight = 1}};
}

// Digs a corridor tile, `width` wide, staying inside the outer wall
static void dig(OPXTilemap* map, int x, int y, int width, const OPXMapTiles* tiles) {
    for (int j = 0; j < width; j++)
        for (int i = 0; i < width; i++)
            set_tile(map, clampi(x + i, 1, map->width - 2), clampi(y + j, 1, map->height - 2), false, tiles);
}

int opx_rooms_generate(OPXTilemap* map, const OPXRoomParams* params, OPXRoom* rooms, int capacity) {
    OPXRoomParams p = params ? *params : opx_rooms_default_params();
    const int w = map->width, h = map->height;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) set_tile(map, x, y, true, &p.tiles);

    int biggest = (w < h ? w : h) - 2;     // the outer wall always stays
    int minSize = p.minSize < 1 ? 1 : p.minSize;
    int maxSize = clampi(p.maxSize, minSize, biggest > minSize ? biggest : minSize);
    int attempts = clampi(p.attempts, 0, 10000);
    if (minSize > biggest || attempts == 0) return 0;
    int corridor = clampi(p.corridorWidth, 1, biggest);

    OPXRoom* placed = malloc((size_t)attempts * sizeof(OPXRoom));
    if (!placed) return 0;
    int count = 0;
    uint32_t rng = p.seed;
    for (int a = 0; a < attempts; a++) {
        OPXRoom r;
        r.width  = opx_random_range(&rng, minSize, maxSize);
        r.height = opx_random_range(&rng, minSize, maxSize);
        r.x = opx_random_range(&rng, 1, w - 1 - r.width);
        r.y = opx_random_range(&rng, 1, h - 1 - r.height);

        bool clear = true;   // at least one wall between rooms
        for (int i = 0; i < count && clear; i++) {
            const OPXRoom* o = &placed[i];
            clear = r.x > o->x + o->width || o->x > r.x + r.width || r.y > o->y + o->height || o->y > r.y + r.height;
        }
        if (clear) placed[count++] = r;
    }

    for (int i = 0; i < count; i++)
        for (int y = 0; y < placed[i].height; y++)
            for (int x = 0; x < placed[i].width; x++)
                set_tile(map, placed[i].x + x, placed[i].y + y, false, &p.tiles);

    // Join each room to the nearest one not joined yet, with an L-shaped corridor
    for (int i = 1; i < count; i++) {
        int ax = placed[i - 1].x + placed[i - 1].width / 2, ay = placed[i - 1].y + placed[i - 1].height / 2;
        int best = i, bestDist = -1;
        for (int j = i; j < count; j++) {
            int d = abs(placed[j].x + placed[j].width / 2 - ax) + abs(placed[j].y + placed[j].height / 2 - ay);
            if (bestDist < 0 || d < bestDist) { bestDist = d; best = j; }
        }
        OPXRoom tmp = placed[i]; placed[i] = placed[best]; placed[best] = tmp;

        int bx = placed[i].x + placed[i].width / 2, by = placed[i].y + placed[i].height / 2;
        bool sidewaysFirst = opx_random_next(&rng) & 1u;
        int x = ax, y = ay;
        dig(map, x, y, corridor, &p.tiles);
        for (int leg = 0; leg < 2; leg++) {
            bool sideways = (leg == 0) == sidewaysFirst;
            while (sideways ? x != bx : y != by) {
                if (sideways) x += x < bx ? 1 : -1;
                else y += y < by ? 1 : -1;
                dig(map, x, y, corridor, &p.tiles);
            }
        }
    }

    for (int i = 0; rooms && i < count && i < capacity; i++) rooms[i] = placed[i];
    free(placed);
    return count;
}

// ── Rivers ────────────────────────────────────────────────────────────────────

OPXRiverParams opx_rivers_default_params(void) {
    return (OPXRiverParams){.seed = 1, .count = 3, .minSource = 3, .fordEvery = 6,
                            .waterId = OPX_TERRAIN_WATER, .fordId = OPX_TERRAIN_SAND};
}

// For every tile, which neighbour water would flow to on its way to the sea. Floods inland from
// the water and the map edge, always from the lowest tiles first, so there are no dead ends.
static bool find_downstream(const OPXTilemap* map, int* downstream) {
    const int w = map->width, h = map->height, n = w * h;
    // One queue per height level: heights are 0..255, so no heap is needed
    int* nextInQueue = malloc((size_t)n * sizeof(int));
    if (!nextInQueue) return false;
    int head[256], tail[256];
    for (int i = 0; i < 256; i++) head[i] = tail[i] = -1;
    for (int i = 0; i < n; i++) downstream[i] = -2;     // not reached yet

#define ENQUEUE(level, node)                                  \
    do {                                                      \
        nextInQueue[node] = -1;                               \
        if (tail[level] >= 0) nextInQueue[tail[level]] = node; \
        else head[level] = node;                              \
        tail[level] = node;                                   \
    } while (0)

    for (int i = 0; i < n; i++) {
        int x = i % w, y = i / w;
        bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1;
        if (!edge && !(map->tiles[i].flags & OPX_TILE_BLOCKED)) continue;
        downstream[i] = -1;                              // a place rivers can end
        ENQUEUE(map->tiles[i].height, i);
    }
    for (int level = 0; level < 256;) {
        int node = head[level];
        if (node < 0) { level++; continue; }
        head[level] = nextInQueue[node];
        if (head[level] < 0) tail[level] = -1;
        for (int d = 0; d < 4; d++) {
            int x = node % w + DX4[d], y = node / w + DY4[d];
            if (!opx_tilemap_in_bounds(map, x, y) || downstream[y * w + x] != -2) continue;
            int m = y * w + x;
            downstream[m] = node;
            // A dip fills up to the level it has to spill over
            int spill = map->tiles[m].height > level ? map->tiles[m].height : level;
            ENQUEUE(spill, m);
        }
    }
#undef ENQUEUE
    free(nextInQueue);
    return true;
}

int opx_rivers_carve(OPXTilemap* map, const OPXRiverParams* params) {
    OPXRiverParams p = params ? *params : opx_rivers_default_params();
    const int w = map->width, n = w * map->height;
    int* downstream = malloc((size_t)n * sizeof(int));
    int* sources    = malloc((size_t)n * sizeof(int));
    int made = 0;
    if (!downstream || !sources || !find_downstream(map, downstream)) goto done;

    uint32_t rng = p.seed;
    for (int r = 0; r < p.count; r++) {
        int candidates = 0;
        for (int i = 0; i < n; i++)
            if (!(map->tiles[i].flags & OPX_TILE_BLOCKED) && map->tiles[i].height >= p.minSource && downstream[i] >= 0)
                sources[candidates++] = i;
        if (!candidates) break;

        int node = sources[opx_random_next(&rng) % (uint32_t)candidates];
        uint8_t level = map->tiles[node].height;
        for (int length = 1; node >= 0; length++) {
            OPXTile* t = &map->tiles[node];
            if ((t->flags & OPX_TILE_BLOCKED) || downstream[node] == -3) break;   // the sea, or another river
            if (t->height < level) level = t->height;    // never uphill
            bool ford = p.fordEvery > 0 && length % (p.fordEvery + 1) == 0;
            t->height = level;
            t->id     = ford ? p.fordId : p.waterId;
            t->flags  = ford ? 0 : OPX_TILE_BLOCKED;
            int next = downstream[node];
            downstream[node] = -3;                       // carved; keeps later rivers off its fords
            node = next;
        }
        made++;
    }

done:
    free(downstream);
    free(sources);
    return made;
}

// ── Biomes ────────────────────────────────────────────────────────────────────

static const OPXBiomeRule DEFAULT_RULES[] = {
    {0, 1, 0.62f, 1.0f, OPX_TERRAIN_SWAMP},    // low and wet
    {0, 2, 0.0f, 0.34f, OPX_TERRAIN_DESERT},   // low and dry
    {1, 4, 0.52f, 1.0f, OPX_TERRAIN_FOREST},   // hills with rain
};

OPXBiomeParams opx_biomes_default_params(void) {
    return (OPXBiomeParams){.seed = 1, .scale = 20.0f, .rules = NULL, .ruleCount = 0};
}

float opx_biome_moisture(const OPXBiomeParams* params, int x, int y) {
    // A different corner of the noise than the terrain uses, so wet does not always mean low
    return opx_noise_fractal((float)x, (float)y, params->seed + 7919u, 3, params->scale < 1.0f ? 1.0f : params->scale, 0.5f);
}

void opx_biomes_apply(OPXTilemap* map, const OPXBiomeParams* params) {
    OPXBiomeParams p = params ? *params : opx_biomes_default_params();
    if (!p.rules) {
        p.rules = DEFAULT_RULES;
        p.ruleCount = (int)(sizeof(DEFAULT_RULES) / sizeof(DEFAULT_RULES[0]));
    }
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            OPXTile* t = opx_tilemap_at(map, x, y);
            if (t->flags & OPX_TILE_BLOCKED) continue;
            float wet = opx_biome_moisture(&p, x, y);
            for (int i = 0; i < p.ruleCount; i++) {
                const OPXBiomeRule* rule = &p.rules[i];
                if (t->height < rule->minHeight || t->height > rule->maxHeight ||
                    wet < rule->minMoisture || wet > rule->maxMoisture) continue;
                t->id = rule->id;
                break;
            }
        }
    }
}
