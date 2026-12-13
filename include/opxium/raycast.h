#ifndef OPXIUM_RAYCAST_H
#define OPXIUM_RAYCAST_H

#include "tilemap.h"
#include "camera.h"

// Straight lines through the tile grid: line of sight, bullets, lasers, ledge checks and mouse
// picking. Every tile the line touches is visited, so nothing is skipped however long it is.
//
//   OPXRayHit hit;
//   if (opx_tilemap_raycast(&map, gun, aim, OPX_TILE_BLOCKED, &hit))
//       spark_at(hit.point);

typedef struct {
    OPXTileCoord tile;      // the tile that stopped the ray
    OPXTileCoord before;    // the open tile the ray came from (equal to `tile` if it started inside)
    Vec3         point;     // where it was hit; z is height in levels (0 for opx_tilemap_raycast)
    Vec3         normal;    // direction the hit face points; (0,0,1) is the top of a tile, a slope
                            // gives a slanted one, and (0,0,0) means the ray started inside the tile
    float        distance;  // from the start to `point` along the ground, in world units
} OPXRayHit;

// Flat ray, for side-view maps and for top-down maps where height does not matter. Stops at the
// first tile with any of `stopFlags` set (for example OPX_TILE_BLOCKED | OPX_TILE_HAZARD). A slope
// (OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_DOWN) stops the ray at its surface; every other tile counts as
// a full square. Outside the map is open space, and a ray that
// ends exactly on a tile's edge has not reached it yet. Returns true on a hit; `hit` may be NULL if
// you only need to know whether there was one.
bool opx_tilemap_raycast(const OPXTilemap* map, Vec2 from, Vec2 to, uint8_t stopFlags, OPXRayHit* hit);

// Ray through a map with heights (2.5D): x and y are world units, z is in height levels. Each tile
// is a solid column from the ground up to its height, so a ray passes over low ground and is
// stopped by cliffs. Tiles with any of `stopFlags` stop it at any height; pass 0 to use heights
// only (water is OPX_TILE_BLOCKED but does not block sight).
bool opx_tilemap_raycast_height(const OPXTilemap* map, Vec3 from, Vec3 to, uint8_t stopFlags, OPXRayHit* hit);

// Can something standing on `from` see something standing on `to`? Both are looked at `eyeHeight`
// levels above their own tile (try 1). The answer is the same in both directions. False if either
// tile is outside the map.
bool opx_tilemap_line_of_sight(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to,
                               float eyeHeight, uint8_t stopFlags);

// The tile drawn under a screen position, taking tile heights into account: clicking a cliff face
// gives the cliff's tile, not the hidden one behind it. Works with every camera projection.
// Returns false if the position is not on the map.
bool opx_tilemap_pick(const OPXTilemap* map, const OPXCamera* cam, Vec2 screen, OPXTileCoord* tile);

#endif // OPXIUM_RAYCAST_H
