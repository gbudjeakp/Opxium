#ifndef OPXIUM_TILEMAP_DRAW_H
#define OPXIUM_TILEMAP_DRAW_H

#include "tilemap.h"
#include "camera.h"
#include "sprite_renderer.h"

// Something special about how one tile id is drawn: water that moves, lava that glows
typedef struct {
    uint16_t        id;
    int             frames;   // shows tiles id, id + 1, ... id + frames - 1 in turn; 0 or 1 = stands still
    float           fps;
    OPXShaderHandle shader;   // {0} = the plain one
} OPXTileEffect;

#define OPX_TILESET_MAX_EFFECTS 32

// A texture plus how it is cut into tiles. A tile's `id` is its frame number in the sheet.
typedef struct {
    OPXTextureHandle texture;
    OPXSpriteSheet   sheet;
    OPXTileEffect    effects[OPX_TILESET_MAX_EFFECTS];
    int              effectCount;
} OPXTileset;

typedef struct {
    int     skipId;     // tile id that is not drawn (for example an "empty" tile); -1 draws all
    uint8_t sideShade;  // brightness 0..255 of cliff faces under raised tiles (default 150)
    uint8_t heightShade; // how much darker each level below the highest ground gets (default 14), so
                         // higher ground reads as nearer; 0 turns it off
    int     layer;      // sprite layer, OPX_LAYER_GROUND by default
    int     raisedLayer; // sprite layer of tiles higher than level 0; -1 (the default): the same. With
                         // OPX_LAYER_OBJECTS walls hide who is behind them and floors stay under everyone
    const Vec3* seen;    // places of people who should stay in sight: in an ISO map, raised tiles in
    int     seenCount;   // front of them are see-through
    bool    topsOnly;   // no cliff faces: for a layer of flowers or rugs that lies on another map
} OPXTileDrawOptions;

OPXTileDrawOptions opx_tile_draw_options(void);

// Draws every visible tile. What you see depends on cam->projection:
//   FLAT         a plain grid; tile height is ignored.
//   TOPDOWN_25D  raised tiles are lifted up the screen and the cliff face below them is drawn
//                with darker copies of the tile, so height reads as depth.
//   ISO          tiles are drawn as diamonds. Tile art must be isoTileW pixels wide with the
//                diamond at the bottom of the image (what is above it stands on the tile). The sides
//                of raised tiles are made of darker copies, the right side darker than the left.
// Tiles use the same depth values as opx_camera_depth(), so with options.layer set to
// OPX_LAYER_OBJECTS they sort together with your characters (a tall tile can then hide someone
// standing behind it). By default tiles are drawn first, under everything.
// cam->tileSize should equal map->tileSize. Pass NULL options for the defaults.
void opx_tilemap_draw(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* tileset,
                      const OPXCamera* cam, const OPXTileDrawOptions* options);

// Range of tile indices (inclusive) that can be on screen, clamped to the map. Exposed so games
// can cull their own objects the same way. If nothing is visible, min > max.
void opx_tilemap_visible_range(const OPXTilemap* map, const OPXCamera* cam,
                               int* minX, int* minY, int* maxX, int* maxY);

#endif // OPXIUM_TILEMAP_DRAW_H
