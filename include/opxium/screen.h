#ifndef OPXIUM_SCREEN_H
#define OPXIUM_SCREEN_H

#include "types.h"
#include "math.h"
#include "sprite_renderer.h"
#include "tilemap.h"

// Light, shadow, and shaders over the whole picture. Call these from your draw function, every
// frame, like drawing a sprite: what you do not ask for again is gone.
//
//   opx_ambient(engine, 0x30305A);                               // night. This one stays.
//   opx_light(engine, torch, 90, 0xFFB060, 1);                   // and walls throw shadows
//   opx_draw_shadow(engine, hero, 14, 0.4f);                     // a soft spot under the feet
//   opx_screen_effect(engine, shockwave, (float[4]){x, y, age, 0});
//
// A scene that uses none of it is drawn straight to the window, as fast as before.

// ── Light ─────────────────────────────────────────────────────────────────────
// Light falls on the ground and on OPX_LAYER_OBJECTS. OPX_LAYER_OVERLAY and the UI are not darkened,
// so sparks, lightning and damage numbers shine by themselves.

// The light there is everywhere, 0xRRGGBB. White is broad daylight (the start, and what every scene
// without an "ambient" goes back to). It can only take light away, so a lamp shows at night, not at noon.
void opx_ambient(OpxiumEngine* engine, uint32_t color);

// A lamp at a place in the world, `radius` world units far. strength 1 is its full colour in the middle.
// Tiles that are OPX_TILE_BLOCKED in the scene's map stop it.
void opx_light(OpxiumEngine* engine, Vec3 at, float radius, uint32_t color, float strength);
// The same, but it goes through walls: the glow of a spell, the moon through a roof
void opx_light_through(OpxiumEngine* engine, Vec3 at, float radius, uint32_t color, float strength);

// What stops light, for a map that is not the scene's, or other tiles: any of `flags`. NULL: the
// scene's map again. Stays until it is changed, so the map has to stay around too.
void opx_light_walls(OpxiumEngine* engine, const OPXTilemap* map, uint8_t flags);

// Ground that is more than a level above a lamp stops its light too, as a wall does: a fire at the foot of
// a cliff does not light what is on top. Stays on until it is turned off.
void opx_light_heights(OpxiumEngine* engine, bool on);
// For pictures with bumps: fills the sprite's params with where the light at `at` comes from, all lamps of the
// last frame together, for opx_bumps() in a shader of yours. shaders/include/opxium.glsl says how the
// picture is made.
void opx_light_on(const OpxiumEngine* engine, OPXSpriteDraw* sprite, Vec3 at);

// Makes a tree or a house see-through while it covers someone. Name who is to be seen with
// opx_scene_keep_in_sight, before drawing, and call this for the sprite. `feet`: where it stands.
void opx_see_through(const OpxiumEngine* engine, OPXSpriteDraw* sprite, Vec3 feet);

// The outline of what a lamp at `at` reaches, as points round it. Needs no engine, so a game can ask
// it too (who stands in the light?). Returns how many points there are, at most `most`; 512 is always
// enough room. map NULL: a circle.
int  opx_light_shape(const OPXTilemap* map, uint8_t flags, Vec2 at, float radius, Vec2* out, int most);

// A soft round shadow on the ground, `width` world units across, under what stands there.
// strength 0 to 1.
void opx_draw_shadow(OpxiumEngine* engine, Vec3 feet, float width, float strength);

// ── Effects over the finished picture ─────────────────────────────────────────
// A shader as for sprites (see opx_assets_shader), but opx_pixel(uv) is the picture of the whole
// screen, uv goes from (0, 0) top left to (1, 1), and opx_params are the four numbers given here.
// Effects are done in the order they were asked for, each on the result of the last.

#define OPX_MAX_SCREEN_EFFECTS 16

void opx_screen_effect(OpxiumEngine* engine, OPXShaderHandle shader, const float params[4]);   // under the UI
void opx_screen_effect_all(OpxiumEngine* engine, OPXShaderHandle shader, const float params[4]);   // the UI too

// ── Used by the engine ────────────────────────────────────────────────────────

typedef struct {
    Vec3     at;
    float    radius, strength;
    uint32_t color;
    bool     through;
    int      view;                            // see opx_split_screen
} OPXLight;

#define OPX_MAX_LAMPS_KEPT 64

typedef struct {
    VkImage         image;
    VkDeviceMemory  memory;
    VkImageView     view;
    VkFramebuffer   framebuffer;
    VkDescriptorSet set;
    VkExtent2D      extent;
} OPXScreenTarget;

typedef struct OPXScreen {
    uint32_t          ambient;
    const OPXTilemap* walls;
    uint8_t           wallFlags;
    OPXLight*         lights;
    int               lightCount, lightCapacity;
    struct { OPXShaderHandle shader; float params[4]; bool all; } effects[OPX_MAX_SCREEN_EFFECTS];
    int               effectCount;
    OPXTextureHandle  blob;                     // the soft spot shadows are drawn with

    OPXScreenTarget   light, scene[2];
    OPXTextureHandle  lightTexture;
    VkImage           picture;                  // drawn this frame without the UI, if savePicture asked for it
    bool              lightsBuilt;
    bool              lit;                      // there is light to draw this frame
    bool              failed;                   // could not be set up; said once
    VkRenderPass      lightPass, scenePass;
    VkSampler         smooth;
    VkPipelineLayout  layout;
    VkPipeline        pipeline;
    struct { VkBuffer buffer; VkDeviceMemory memory; void* mapped; uint32_t capacity; } vertices[OPX_SPRITE_FRAMES];
    uint32_t          vertexCount;
    OPXLight          before[OPX_MAX_LAMPS_KEPT];   // the last frame's, for opx_light_on
    int               beforeCount;
    uint32_t          viewEnds[OPX_MAX_VIEWS];  // how many of the vertices each view's lamps end at
    bool              heights;
} OPXScreen;

void opx_screen_init(OpxiumEngine* engine);
void opx_screen_destroy(OpxiumEngine* engine);
void opx_screen_resized(OpxiumEngine* engine);                 // the GPU must be idle
void opx_screen_view_end(OpxiumEngine* engine, int view);     // one view has been drawn
void opx_screen_prepare(OpxiumEngine* engine, uint32_t frame);   // after the game has drawn
void opx_screen_record(OpxiumEngine* engine, VkCommandBuffer cmd, uint32_t imageIndex);   // the frame's passes
void opx_screen_clear(OpxiumEngine* engine);                   // the frame is over

#endif // OPXIUM_SCREEN_H
