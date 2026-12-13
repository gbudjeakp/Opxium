#include "opxium/raycast.h"
#include <math.h>
#include <string.h>

#define TIE_EPS    1e-9   // two grid lines crossed at once: the ray goes exactly through a corner
#define HEIGHT_EPS 1e-4   // skimming along the top of flat ground is not a hit

typedef struct {
    const OPXTilemap* map;
    double  x, y, z;       // start, in tiles (z in levels)
    double  dx, dy, dz;    // full length of the ray
    uint8_t stopFlags;
    bool    useHeight;
} Ray;

// Does this tile stop the ray while it crosses it from t0 to t1? Sets *tHit to where.
static bool tile_stops(const Ray* r, int x, int y, double t0, double t1, double* tHit, bool* onTop) {
    const OPXTile* tile = opx_tilemap_at(r->map, x, y);
    if (!tile) return false;
    *tHit = t0;
    *onTop = false;
    if (tile->flags & r->stopFlags) return true;
    if (!r->useHeight) return false;

    double top = (double)tile->height - HEIGHT_EPS;
    if (r->z + r->dz * t0 < top) return true;          // hits the side
    if (r->z + r->dz * t1 < top) {                     // comes down onto the top
        *tHit = ((double)tile->height - r->z) / r->dz;
        if (*tHit < t0) *tHit = t0;
        if (*tHit > t1) *tHit = t1;
        *onTop = true;
        return true;
    }
    return false;
}

static void fill_hit(const Ray* r, OPXRayHit* hit, int x, int y, int px, int py, double t, bool onTop) {
    if (!hit) return;
    const double ts = r->map->tileSize;
    hit->tile     = (OPXTileCoord){x, y};
    hit->before   = (OPXTileCoord){px, py};
    hit->point    = vec3((float)((r->x + r->dx * t) * ts), (float)((r->y + r->dy * t) * ts),
                         (float)(r->z + r->dz * t));
    hit->normal   = onTop ? vec3(0, 0, 1) : vec3((float)(px - x), (float)(py - y), 0);
    hit->distance = (float)(sqrt(r->dx * r->dx + r->dy * r->dy) * t * ts);
}

// Narrows [*t0, *t1] to the part of the ray between 0 and `size` on one axis
static bool clip_axis(double start, double delta, double size, double* t0, double* t1) {
    if (delta == 0.0) return start >= 0.0 && start < size;
    double a = -start / delta, b = (size - start) / delta;
    if (a > b) { double tmp = a; a = b; b = tmp; }
    if (a > *t0) *t0 = a;
    if (b < *t1) *t1 = b;
    return *t0 <= *t1;
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static bool cast(const Ray* r, OPXRayHit* hit) {
    if (hit) memset(hit, 0, sizeof(*hit));
    const int w = r->map->width, h = r->map->height;
    if (!r->map->tiles || !isfinite(r->x + r->dx) || !isfinite(r->y + r->dy) || !isfinite(r->z + r->dz)) return false;

    // Only the part over the map matters, which also keeps very long rays cheap
    double t = 0.0, tEnd = 1.0;
    if (!clip_axis(r->x, r->dx, w, &t, &tEnd) || !clip_axis(r->y, r->dy, h, &t, &tEnd)) return false;

    int x = clamp_int((int)floor(r->x + r->dx * t), 0, w - 1);
    int y = clamp_int((int)floor(r->y + r->dy * t), 0, h - 1);
    const int sx = r->dx > 0 ? 1 : (r->dx < 0 ? -1 : 0);
    const int sy = r->dy > 0 ? 1 : (r->dy < 0 ? -1 : 0);

    // The tile it came from; when entering from outside that is the one just over the edge
    int px = x, py = y;
    if (t > 0.0) {
        double ex = r->x + r->dx * t;
        bool throughSide = sx != 0 && fabs(ex - (sx > 0 ? 0.0 : (double)w)) < 1e-6;
        if (throughSide) px = x - sx; else py = y - sy;
    }

    for (;;) {
        // Where the ray crosses the next vertical and horizontal grid lines
        double tx = sx ? ((double)(x + (sx > 0)) - r->x) / r->dx : INFINITY;
        double ty = sy ? ((double)(y + (sy > 0)) - r->y) / r->dy : INFINITY;
        double next = fmin(fmin(tx, ty), tEnd);

        double tHit;
        bool onTop;
        if (tile_stops(r, x, y, t, next, &tHit, &onTop)) {
            fill_hit(r, hit, x, y, px, py, tHit, onTop);
            return true;
        }
        if (fmin(tx, ty) >= tEnd) return false;

        px = x;
        py = y;
        if (fabs(tx - ty) < TIE_EPS) {
            // Exactly through a corner: it squeezes past one blocked side tile but not between two
            double hx, hy;
            bool topX, topY;
            bool sideX = tile_stops(r, x + sx, y, next, next, &hx, &topX);
            bool sideY = tile_stops(r, x, y + sy, next, next, &hy, &topY);
            if (sideX && sideY) {
                fill_hit(r, hit, x + sx, y, px, py, hx, false);
                return true;
            }
            x += sx;
            y += sy;
        } else if (tx < ty) {
            x += sx;
        } else {
            y += sy;
        }
        t = next;
        if (!opx_tilemap_in_bounds(r->map, x, y)) return false;
    }
}

static Ray make_ray(const OPXTilemap* map, Vec3 from, Vec3 to, uint8_t stopFlags, bool useHeight) {
    const double ts = map->tileSize > 0.0f ? map->tileSize : 1.0;
    Ray r = {map, from.x / ts, from.y / ts, from.z,
             ((double)to.x - from.x) / ts, ((double)to.y - from.y) / ts, (double)to.z - from.z,
             stopFlags, useHeight};
    return r;
}

bool opx_tilemap_raycast(const OPXTilemap* map, Vec2 from, Vec2 to, uint8_t stopFlags, OPXRayHit* hit) {
    Ray r = make_ray(map, vec3(from.x, from.y, 0), vec3(to.x, to.y, 0), stopFlags, false);
    return cast(&r, hit);
}

bool opx_tilemap_raycast_height(const OPXTilemap* map, Vec3 from, Vec3 to, uint8_t stopFlags, OPXRayHit* hit) {
    Ray r = make_ray(map, from, to, stopFlags, true);
    return cast(&r, hit);
}

bool opx_tilemap_line_of_sight(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to,
                               float eyeHeight, uint8_t stopFlags) {
    const OPXTile* a = opx_tilemap_at(map, from.x, from.y);
    const OPXTile* b = opx_tilemap_at(map, to.x, to.y);
    if (!a || !b) return false;
    Vec2 pa = opx_tilemap_tile_center(map, from), pb = opx_tilemap_tile_center(map, to);
    return !opx_tilemap_raycast_height(map, vec3(pa.x, pa.y, (float)a->height + eyeHeight),
                                       vec3(pb.x, pb.y, (float)b->height + eyeHeight), stopFlags, NULL);
}

bool opx_tilemap_pick(const OPXTilemap* map, const OPXCamera* cam, Vec2 screen, OPXTileCoord* tile) {
    int top = 0;
    if (cam->projection != OPX_PROJ_FLAT)
        for (int i = 0; i < map->width * map->height; i++)
            if (map->tiles[i].height > top) top = map->tiles[i].height;

    // Higher surfaces are drawn over lower ones, so look from the top level down. A tile taller
    // than the level we are looking at shows its cliff face there.
    for (int level = top; level >= 0; level--) {
        OPXTileCoord c = opx_tilemap_world_to_tile(map, opx_camera_screen_to_world(cam, screen, (float)level));
        const OPXTile* t = opx_tilemap_at(map, c.x, c.y);
        if (t && (cam->projection == OPX_PROJ_FLAT || t->height >= level)) {
            if (tile) *tile = c;
            return true;
        }
    }
    return false;
}
