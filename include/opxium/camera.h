#ifndef OPXIUM_CAMERA_H
#define OPXIUM_CAMERA_H

#include "math.h"

// Turns world positions into screen positions. World X and Y lie on the ground plane (Y grows
// "down" the map, like tilemap rows); Z is height in tile height levels. Screen units are
// logical window pixels with (0,0) at the top left.
//
//   FLAT        plain 2D. Height is ignored. Use for side-view platformers and flat top-down maps.
//   TOPDOWN_25D top-down with height: things higher up are drawn `heightScale` pixels higher on
//               screen per level, so cliffs and jumps read as depth.
//   ISO         isometric diamond grid. One tile is isoTileW x isoTileH pixels on screen. World X
//               goes down to the right and world Y down to the left.
typedef enum {
    OPX_PROJ_FLAT,
    OPX_PROJ_TOPDOWN_25D,
    OPX_PROJ_ISO,
} OPXProjection;

typedef struct OPXCamera {
    OPXProjection projection;
    Vec2  position;     // world point shown at the centre of the screen
    float zoom;         // screen pixels per world unit (1 = pixel for pixel)
    float viewW, viewH; // screen size in pixels; the engine updates these every frame
    float tileSize;     // world units per tile edge (used by ISO)
    float heightScale;  // pixels per height level (TOPDOWN_25D, ISO)
    float isoTileW;     // ISO diamond width in pixels
    float isoTileH;     // ISO diamond height in pixels
    Vec2  shake;        // screen pixels everything is moved by this frame; the engine sets it from
                        // opx_camera_shake (shortcuts.h)
    const struct OPXTilemap* ground;   // ISO: the map whose raised tiles can hide what is behind them.
                        // The engine sets it to the scene's; NULL for none.
} OPXCamera;

// zoom 1, FLAT, looking at the world origin. tileSize defaults to 16.
OPXCamera opx_camera_default(void);

// World position (with height) to screen position
Vec2 opx_camera_world_to_screen(const OPXCamera* cam, Vec3 world);

// Screen position back to a world position on the plane at height `z` (for mouse picking)
Vec2 opx_camera_screen_to_world(const OPXCamera* cam, Vec2 screen, float z);

// Turns a direction on the screen (the stick, the arrow keys; Y down) into the direction in the world
// that looks the same: with ISO, pushing up walks up the screen. As long as what it was given.
Vec2 opx_camera_turn(const OPXCamera* cam, Vec2 direction);

// Sort key for drawing: sprites with a larger key are drawn on top (nearer the viewer)
float opx_camera_depth(const OPXCamera* cam, Vec3 world);

// Eases the camera towards `target`. `speed` is how fast it catches up (try 8); 0 or less snaps.
void opx_camera_follow(OPXCamera* cam, Vec2 target, float dt, float speed);

// Keeps the camera inside a world rectangle so the edge of the map never scrolls into view.
// If the map is smaller than the view the camera centres on it. An ISO map is a diamond, so there only
// the point the camera looks at is kept inside.
void opx_camera_clamp(OPXCamera* cam, Vec2 worldMin, Vec2 worldMax);

#endif // OPXIUM_CAMERA_H
