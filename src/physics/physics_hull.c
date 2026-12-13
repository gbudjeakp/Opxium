#include "physics_internal.h"
#include <stdlib.h>
#include <string.h>

// ── From points to a solid ────────────────────────────────────────────────────
//
// Take any three of the points and lay a sheet of paper on them. If all other points are on the
// same side of the sheet, those three lie on a side of the solid. Trying all threes is slow for
// thousands of points and quick for the 32 we allow.
//
// The trouble with this is rounding: with fractions, a fourth point of the same side may seem to
// be a tiny bit above the paper. So the points are first put on a fine grid of whole numbers, with
// which a computer makes no mistakes. Doubles hold whole numbers up to 2^53; here they stay below
// 2^49.

#define GRID 16384.0

typedef struct { double v[3]; } Spot;

static Spot spot_sub(Spot a, Spot b) { return (Spot){{a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2]}}; }
static double spot_dot(Spot a, Spot b) { return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2]; }
static Spot spot_cross(Spot a, Spot b) {
    return (Spot){{a.v[1] * b.v[2] - a.v[2] * b.v[1], a.v[2] * b.v[0] - a.v[0] * b.v[2], a.v[0] * b.v[1] - a.v[1] * b.v[0]}};
}

// The corners among `count` points of one side, counterclockwise seen from outside. Walks around
// them, each time to the point that has all others on its left. Returns how many, 0 if it fails.
static int walk_around(const Spot* spots, const uint8_t* side, int count, Spot normal, uint8_t* out) {
    // Seen along the axis the side faces most, it is a flat picture
    int drop = 0;
    for (int k = 1; k < 3; k++) if (fabs(normal.v[k]) > fabs(normal.v[drop])) drop = k;
    int u = (drop + 1) % 3, v = (drop + 2) % 3;
    if (normal.v[drop] < 0) { int swap = u; u = v; v = swap; }

    int start = side[0];
    for (int i = 1; i < count; i++) {
        const double *p = spots[side[i]].v, *q = spots[start].v;
        if (p[u] < q[u] || (p[u] == q[u] && p[v] < q[v])) start = side[i];
    }
    int corners = 0, at = start;
    do {
        if (corners == count) return 0;
        out[corners++] = (uint8_t)at;
        int next = -1;
        double nextU = 0, nextV = 0;
        for (int i = 0; i < count; i++) {
            double pu = spots[side[i]].v[u] - spots[at].v[u], pv = spots[side[i]].v[v] - spots[at].v[v];
            if (pu == 0 && pv == 0) continue;
            double turn = nextU * pv - nextV * pu;
            // Of several in one line the furthest counts: the others are not corners
            if (next < 0 || turn < 0 || (turn == 0 && pu * pu + pv * pv > nextU * nextU + nextV * nextV)) {
                next = side[i];
                nextU = pu;
                nextV = pv;
            }
        }
        if (next < 0) return 0;
        at = next;
    } while (at != start);
    return corners >= 3 ? corners : 0;
}

// Fills in the sides and edges. Points up to `slack` off a side are taken to be on it, which makes
// one side of, say, a turned square whose corners were rounded. Too much slack can give nonsense,
// so the result is checked: false means try again with less.
static bool find_sides(Spot* spots, int count, double slack, OPXHull* h) {
    uint32_t found[OPX_HULL_MAX_FACES];   // which points are on each side, a bit for each
    h->faceCount = h->edgeCount = 0;
    h->firstCorner[0] = 0;
    for (int i = 0; i < count; i++) for (int j = i + 1; j < count; j++) for (int k = j + 1; k < count; k++) {
        Spot normal = spot_cross(spot_sub(spots[j], spots[i]), spot_sub(spots[k], spots[i]));
        double length = sqrt(spot_dot(normal, normal));
        if (length <= slack * GRID) continue;   // (nearly) in one line, so not a clear direction
        bool above = false, below = false;
        uint32_t on = 0;
        for (int p = 0; p < count && !(above && below); p++) {
            double height = spot_dot(normal, spot_sub(spots[p], spots[i]));
            if (fabs(height) <= slack * length) on |= 1u << p;
            else if (height > 0) above = true;
            else below = true;
        }
        if (above && below) continue;
        bool known = false;
        for (int f = 0; f < h->faceCount && !known; f++) known = (on & ~found[f]) == 0;
        if (known) continue;
        if (above) for (int a = 0; a < 3; a++) normal.v[a] = -normal.v[a];
        if (h->faceCount == OPX_HULL_MAX_FACES) return false;

        uint8_t side[OPX_HULL_MAX_POINTS], loop[OPX_HULL_MAX_POINTS];
        int onSide = 0;
        for (int p = 0; p < count; p++) if (on & (1u << p)) side[onSide++] = (uint8_t)p;
        int corners = walk_around(spots, side, onSide, normal, loop), first = h->firstCorner[h->faceCount];
        if (corners == 0 || first + corners > 2 * OPX_HULL_MAX_EDGES) return false;
        memcpy(&h->corners[first], loop, (size_t)corners);
        found[h->faceCount++] = on;
        h->firstCorner[h->faceCount] = (uint8_t)(first + corners);
    }

    // Every edge must belong to exactly two sides, which go along it in opposite directions
    const uint8_t missing = 255;
    uint32_t used = 0;
    for (int f = 0; f < h->faceCount; f++) {
        int first = h->firstCorner[f], corners = h->firstCorner[f + 1] - first;
        for (int c = 0; c < corners; c++) {
            uint8_t from = h->corners[first + c], to = h->corners[first + (c + 1) % corners];
            used |= 1u << from;
            int e = 0;
            while (e < h->edgeCount && !(h->edges[e].from == to && h->edges[e].to == from && h->edges[e].right == missing)) e++;
            if (e < h->edgeCount) { h->edges[e].right = (uint8_t)f; continue; }
            if (e == OPX_HULL_MAX_EDGES) return false;
            h->edges[h->edgeCount++] = (OPXHullEdge){from, to, (uint8_t)f, missing};
        }
    }
    for (int e = 0; e < h->edgeCount; e++) if (h->edges[e].right == missing) return false;
    int corners = 0;
    for (uint32_t bits = used; bits; bits &= bits - 1) corners++;
    if (corners - h->edgeCount + h->faceCount != 2) return false;   // true for every solid without holes (Euler)

    // Forget points that turned out to be inside
    uint8_t place[OPX_HULL_MAX_POINTS] = {0};
    h->pointCount = 0;
    for (int p = 0; p < count; p++) {
        if (!(used & (1u << p))) continue;
        h->points[h->pointCount] = h->points[p];
        spots[h->pointCount]     = spots[p];
        place[p] = (uint8_t)h->pointCount++;
    }
    for (int c = 0; c < h->firstCorner[h->faceCount]; c++) h->corners[c] = place[h->corners[c]];
    for (int e = 0; e < h->edgeCount; e++) {
        h->edges[e].from = place[h->edges[e].from];
        h->edges[e].to   = place[h->edges[e].to];
    }
    return true;
}

// ── Where the mass is ─────────────────────────────────────────────────────────

// Which way each side faces, again from the whole numbers: a narrow side has hardly any width to
// tell that from. False if a point sticks out of a side or a corner lies too far under it.
static bool measure_sides(OPXHull* h, const Spot* spots, float size) {
    for (int f = 0; f < h->faceCount; f++) {
        const uint8_t* c = &h->corners[h->firstCorner[f]];
        int corners = h->firstCorner[f + 1] - h->firstCorner[f];
        Spot normal = {{0, 0, 0}};
        for (int i = 2; i < corners; i++) {   // the sum over all triangles evens out rounding
            Spot part = spot_cross(spot_sub(spots[c[i - 1]], spots[c[0]]), spot_sub(spots[c[i]], spots[c[0]]));
            for (int k = 0; k < 3; k++) normal.v[k] += part.v[k];
        }
        double length = sqrt(spot_dot(normal, normal));
        if (length <= 0) return false;
        h->normals[f] = vec3((float)(normal.v[0] / length), (float)(normal.v[1] / length), (float)(normal.v[2] / length));
        float lowest = INFINITY;
        h->limits[f] = -INFINITY;
        for (int i = 0; i < h->pointCount; i++) h->limits[f] = fmaxf(h->limits[f], vec3_dot(h->normals[f], h->points[i]));
        for (int i = 0; i < corners; i++) lowest = fminf(lowest, vec3_dot(h->normals[f], h->points[c[i]]));
        if (h->limits[f] - lowest > size * 5e-4f) return false;
    }
    return true;
}

// Cuts the solid into pyramids from a point in the middle to every triangle on the outside, and
// adds up what each contributes
static bool measure_mass(OPXHull* h) {
    static const int first[6] = {0, 1, 2, 0, 0, 1}, second[6] = {0, 1, 2, 1, 2, 2};
    Vec3 middle = vec3_zero(), centre = vec3_zero();
    for (int i = 0; i < h->pointCount; i++) middle = vec3_add(middle, vec3_scale(h->points[i], 1.0f / (float)h->pointCount));
    float volume = 0.0f, spread[6] = {0};
    for (int f = 0; f < h->faceCount; f++) {
        const uint8_t* c = &h->corners[h->firstCorner[f]];
        for (int i = 2; i < h->firstCorner[f + 1] - h->firstCorner[f]; i++) {
            Vec3 p[3] = {vec3_sub(h->points[c[0]], middle), vec3_sub(h->points[c[i - 1]], middle), vec3_sub(h->points[c[i]], middle)};
            Vec3 sum = vec3_add(vec3_add(p[0], p[1]), p[2]);
            float part = vec3_dot(p[0], vec3_cross(p[1], p[2])) / 6.0f;
            volume += part;
            centre = vec3_add(centre, vec3_scale(sum, part / 4.0f));
            for (int k = 0; k < 6; k++) {
                int a = first[k], b = second[k];
                spread[k] += part / 20.0f * (p[0].v[a] * p[0].v[b] + p[1].v[a] * p[1].v[b] + p[2].v[a] * p[2].v[b] + sum.v[a] * sum.v[b]);
            }
        }
    }
    if (!(volume > 0.0f)) return false;
    centre = vec3_scale(centre, 1.0f / volume);
    // So far as seen from `middle`; now as seen from the body
    for (int k = 0; k < 6; k++) {
        int a = first[k], b = second[k];
        h->spread[k] = spread[k] / volume + middle.v[a] * centre.v[b] + centre.v[a] * middle.v[b] + middle.v[a] * middle.v[b];
    }
    h->volume = volume;
    h->centre = vec3_add(centre, middle);
    h->innerRadius = INFINITY;
    for (int f = 0; f < h->faceCount; f++)
        h->innerRadius = fminf(h->innerRadius, h->limits[f] - vec3_dot(h->normals[f], h->centre));
    return true;
}

OPXHull* opx_hull_make(const Vec3* points, int count, const char** why) {
    *why = "it needs 4 to 32 points";
    if (!points || count < 4 || count > OPX_HULL_MAX_POINTS) return NULL;
    *why = "a point is not a number";
    Vec3 low = points[0], high = points[0];
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < 3; k++) {
            if (!isfinite(points[i].v[k])) return NULL;
            low.v[k]  = fminf(low.v[k], points[i].v[k]);
            high.v[k] = fmaxf(high.v[k], points[i].v[k]);
        }
    }
    *why = "out of memory";
    OPXHull* h = calloc(1, sizeof(*h));
    if (!h) return NULL;

    Vec3 size = vec3_sub(high, low);
    float longest = fmaxf(size.x, fmaxf(size.y, size.z));
    double scale = 2.0 * GRID / longest;
    Spot spots[OPX_HULL_MAX_POINTS], work[OPX_HULL_MAX_POINTS];
    Vec3 kept[OPX_HULL_MAX_POINTS];
    int different = 0;
    for (int i = 0; i < count && isfinite(scale); i++) {
        Spot s;
        for (int k = 0; k < 3; k++) s.v[k] = round(((double)points[i].v[k] - low.v[k]) * scale);
        bool twice = false;
        for (int j = 0; j < different && !twice; j++) twice = memcmp(&s, &spots[j], sizeof(s)) == 0;
        if (twice) continue;
        kept[different]    = points[i];
        spots[different++] = s;
    }
    *why = "its points are all in one plane";
    static const double slacks[3] = {6.0, 1.5, 0.0};   // the last one always works
    for (int i = 0; i < 3 && different >= 4; i++) {
        memcpy(h->points, kept, (size_t)different * sizeof(Vec3));
        memcpy(work, spots, sizeof(work));
        if (find_sides(work, different, slacks[i], h) && measure_sides(h, work, longest) && measure_mass(h) &&
            h->innerRadius > longest * 1e-4f) return h;   // thinner than that is as good as flat
    }
    free(h);
    return NULL;
}

// ── The box ───────────────────────────────────────────────────────────────────

// Corner i has x = 1 if bit 0 of i is set, y = 1 for bit 1 and z = 1 for bit 2. The sides are
// right, left, top, bottom, front and back: two for each axis, the positive one first.
const OPXHull opx_box_hull = {
    .pointCount = 8, .faceCount = 6, .edgeCount = 12,
    .points = {{{-1,-1,-1}}, {{1,-1,-1}}, {{-1,1,-1}}, {{1,1,-1}}, {{-1,-1,1}}, {{1,-1,1}}, {{-1,1,1}}, {{1,1,1}}},
    .normals = {{{1,0,0}}, {{-1,0,0}}, {{0,1,0}}, {{0,-1,0}}, {{0,0,1}}, {{0,0,-1}}},
    .limits = {1, 1, 1, 1, 1, 1},
    .firstCorner = {0, 4, 8, 12, 16, 20, 24},
    .corners = {1,3,7,5,  0,4,6,2,  2,6,7,3,  0,1,5,4,  4,5,7,6,  0,2,3,1},
    .edges = {{1,3,0,5}, {3,7,0,2}, {7,5,0,4}, {5,1,0,3}, {0,4,1,3}, {4,6,1,4},
              {6,2,1,2}, {2,0,1,5}, {6,7,2,4}, {3,2,2,5}, {0,1,3,5}, {5,4,3,4}},
};
