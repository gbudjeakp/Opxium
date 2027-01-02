#ifndef OPXIUM_SHORTCUTS_H
#define OPXIUM_SHORTCUTS_H

#include "engine.h"

// Shortcuts that use the engine's camera, current scene and mouse, so the common things take one
// line: where the mouse is in the world, which tile it is on, a camera that follows the hero but
// never shows past the edge of the map, a shake when something explodes, and boxes and lines
// drawn in the world.
//
//   OPXTileCoord t = opx_mouse_tile(engine);
//   if (opx_action_pressed(&engine->input, "dig")) opx_tilemap_set(opx_scene_map(engine), t.x, t.y, opx_tile(0, 0));
//   opx_camera_track(engine, hero.position, dt);
//   if (exploded) opx_camera_shake(engine, 0.6f);

// ── Where things are ──────────────────────────────────────────────────────────

Vec2 opx_world_to_screen(const OpxiumEngine* engine, Vec3 world);
Vec2 opx_screen_to_world(const OpxiumEngine* engine, Vec2 screen);   // on the ground, at height 0
Vec2 opx_mouse_screen(const OpxiumEngine* engine);
Vec2 opx_mouse_world(const OpxiumEngine* engine);
// The tile of the current scene under the mouse, the one you see: the top and sides of raised tiles
// count. It may be outside the map: check with
// opx_tilemap_in_bounds, or use opx_mouse_tile_at, which says.
OPXTileCoord opx_mouse_tile(const OpxiumEngine* engine);
// The same, and the tile itself; NULL if the mouse is not over the map
OPXTile*     opx_mouse_tile_at(const OpxiumEngine* engine, OPXTileCoord* coord);
// The current scene's map, or NULL before one has loaded
OPXTilemap*  opx_scene_map(OpxiumEngine* engine);

// ── The camera ────────────────────────────────────────────────────────────────

// Follows `target` smoothly and keeps the camera inside the current scene's map
void opx_camera_track(OpxiumEngine* engine, Vec2 target, float dt);
// The same, kept inside `bounds` (world units): for a map you made yourself, opx_tilemap_bounds(&map)
void opx_camera_track_in(OpxiumEngine* engine, Vec2 target, OPXRect bounds, float dt);
// Shakes the camera: 0.3 for a hit, 1 for an explosion. Shakes add up and die away by themselves.
void opx_camera_shake(OpxiumEngine* engine, float amount);

// ── Drawing in the world ──────────────────────────────────────────────────────
// Positions and sizes are in world units, like the map. Colours are 0xRRGGBB. Call these from your
// draw function; they go over the tiles and under nothing else unless you say (OPX_LAYER_OVERLAY).

// One frame of a picture or sheet standing at `feet` (the middle of its bottom edge)
void opx_draw_art_frame(OpxiumEngine* engine, const OPXArt* art, int frame, Vec3 feet, bool flipX);
void opx_draw_box(OpxiumEngine* engine, OPXRect world, uint32_t color, float alpha, int layer);
// Only the edge, `thickness` screen pixels wide: for seeing where hit boxes and areas are
void opx_draw_outline(OpxiumEngine* engine, OPXRect world, uint32_t color, float thickness, int layer);
void opx_draw_line(OpxiumEngine* engine, Vec2 from, Vec2 to, uint32_t color, float thickness, int layer);

// ── Time ──────────────────────────────────────────────────────────────────────
// The dt your update gets is the game's time. While paused it is 0, so everything that moves by dt
// stands still, and fixed steps and physics stop; input, the UI and drawing go on, so a pause
// menu works. engine->realDeltaTime is the time that passed whatever the game's time does.

void   opx_pause(OpxiumEngine* engine, bool paused);
bool   opx_is_paused(const OpxiumEngine* engine);
void   opx_time_scale(OpxiumEngine* engine, float scale);   // 0.5 slow motion, 2 twice as fast
// Stops the game's time for a moment, so a heavy hit is felt (0.05 to 0.15 seconds)
void   opx_hit_stop(OpxiumEngine* engine, float seconds);
double opx_game_time(const OpxiumEngine* engine);           // seconds the game's time has run

// ── Fading the screen ─────────────────────────────────────────────────────────
// A colour over everything, the UI too, that comes and goes over some seconds

void  opx_fade_out(OpxiumEngine* engine, float seconds, uint32_t color);   // 0x000000 for black
void  opx_fade_in(OpxiumEngine* engine, float seconds);
// Fades out, changes to the scene while the screen is covered, and fades in again. While something is
// being read ahead (see loading.h) it stays covered.
void  opx_fade_to_scene(OpxiumEngine* engine, const char* scene, float seconds);
bool  opx_fading(const OpxiumEngine* engine);
float opx_fade_amount(const OpxiumEngine* engine);   // 0 clear to 1 covered
void  opx_fade_update(OpxiumEngine* engine, float realDt);   // the engine calls this every frame

// ── Frames ─────────────────────────────────────────────────────────────────────
// With "lowPower" in config/game.json, draws at the full rate for this many seconds (for an
// animation that is not started by input). Does nothing otherwise.
void opx_redraw(OpxiumEngine* engine, float seconds);

// ── Music ─────────────────────────────────────────────────────────────────────
// One piece of music at a time, from the game's audio folder, playing round and round. A new
// one fades in while the old one fades out. It is in the music group (see audio.h) so a volume
// slider for music turns it up and down.

void opx_music_play(OpxiumEngine* engine, const char* relative, float fadeSeconds);
void opx_music_stop(OpxiumEngine* engine, float fadeSeconds);

#endif // OPXIUM_SHORTCUTS_H
