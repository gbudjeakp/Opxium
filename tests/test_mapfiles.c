// Unit tests for maps from Tiled and LDtk (no GPU or window needed)
#include "opxium/mapfile.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static const OPXSceneEntity* entity(const OPXScene* s, const char* type) {
    for (int i = 0; i < s->entityCount; i++) if (strcmp(s->entities[i].type, type) == 0) return &s->entities[i];
    return NULL;
}

static const OPXTile* at(const OPXScene* s, int x, int y) { return opx_tilemap_at(&s->map, x, y); }

// Files beside the map, for the reader to ask for
static char* read_beside(const char* path, void* userData) {
    (void)userData;
    const char* text = NULL;
    if (strcmp(path, "sets/props.tsj") == 0)
        text = "{\"tilecount\": 4, \"tiles\": [{\"id\": 1, \"type\": \"Ladder\"}, {\"id\": 2, \"class\": \"chest\"}]}";
    if (strcmp(path, "more.tsx") == 0)
        text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<tileset version=\"1.10\" name=\"more\" tilewidth=\"16\" tileheight=\"16\" tilecount=\"8\" columns=\"4\">"
               "<image source=\"../assets/more.png\" width=\"64\" height=\"32\"/>"
               "<tile id=\"4\" type=\"wall\"><animation><frame tileid=\"6\" duration=\"100\"/><frame tileid=\"2\" duration=\"100\"/></animation></tile></tileset>";
    if (strcmp(path, "world/Cave.ldtkl") == 0)
        text = "{\"identifier\": \"Cave\", \"pxWid\": 32, \"pxHei\": 16, \"layerInstances\": ["
               "{\"__type\": \"IntGrid\", \"__identifier\": \"Collision\", \"__gridSize\": 16, \"__cWid\": 2, \"__cHei\": 1,"
               " \"layerDefUid\": 99, \"intGridCsv\": [0, 1]}]}";
    if (!text) return NULL;
    char* copy = malloc(strlen(text) + 1);
    strcpy(copy, text);
    return copy;
}

static const OPXMapFileOptions OPTIONS = {"scenes", read_beside, NULL};

static void test_paths_and_names(void) {
    char out[128];
    CHECK(opx_mapfile_asset_path("scenes", "../assets/tilesets/tiles.png", out, sizeof(out)) && strcmp(out, "tilesets/tiles.png") == 0);
    CHECK(opx_mapfile_asset_path("scenes", "..\\assets\\a\\.\\b.png", out, sizeof(out)) && strcmp(out, "a/b.png") == 0);
    CHECK(opx_mapfile_asset_path("scenes/sets", "../../assets/x.png", out, sizeof(out)) && strcmp(out, "x.png") == 0);
    CHECK(opx_mapfile_asset_path("scenes", "/Users/me/game/assets/t/tiles.png", out, sizeof(out)) && strcmp(out, "t/tiles.png") == 0);
    CHECK(!opx_mapfile_asset_path("scenes", "tiles.png", out, sizeof(out)));          // in scenes/, not assets/
    CHECK(!opx_mapfile_asset_path("scenes", "../../../assets/x.png", out, sizeof(out)));   // outside the project

    CHECK(opx_mapfile_flags_named("Solid") == OPX_TILE_BLOCKED);
    CHECK(opx_mapfile_flags_named("one-way") == OPX_TILE_ONEWAY);
    CHECK(opx_mapfile_flags_named("Spikes") == OPX_TILE_HAZARD);
    CHECK(opx_mapfile_flags_named("climb") == OPX_TILE_LADDER);
    CHECK(opx_mapfile_flags_named("grass") == 0);

    CHECK(opx_mapfile_is_tiled("{\"orientation\":\"orthogonal\",\"tilewidth\":16,\"layers\":[]}"));
    CHECK(!opx_mapfile_is_tiled("{\"mode\":\"sideview2d\",\"tilemap\":\"a.json\"}"));
}

static const char* TILED =
    "{\"type\": \"map\", \"tiledversion\": \"1.10\", \"orientation\": \"orthogonal\", \"infinite\": false,"
    " \"width\": 4, \"height\": 3, \"tilewidth\": 16, \"tileheight\": 16, \"backgroundcolor\": \"#ff336699\","
    " \"properties\": [{\"name\": \"mode\", \"type\": \"string\", \"value\": \"topdown25d\"},"
    "                  {\"name\": \"zoom\", \"type\": \"float\", \"value\": 3},"
    "                  {\"name\": \"music\", \"type\": \"string\", \"value\": \"music/cave.ogg\"}],"
    " \"tilesets\": ["
    "   {\"firstgid\": 1, \"name\": \"tiles\", \"image\": \"../assets/tilesets/tiles.png\", \"imagewidth\": 64, \"imageheight\": 64,"
    "    \"tilewidth\": 16, \"tileheight\": 16, \"spacing\": 1, \"margin\": 2, \"tilecount\": 16, \"columns\": 4,"
    "    \"tiles\": [{\"id\": 0, \"properties\": [{\"name\": \"solid\", \"type\": \"bool\", \"value\": true}]},"
    "              {\"id\": 3, \"properties\": [{\"name\": \"height\", \"type\": \"int\", \"value\": 2},"
    "                                          {\"name\": \"slope\", \"type\": \"string\", \"value\": \"up\"}]},"
    "              {\"id\": 5, \"animation\": [{\"tileid\": 5, \"duration\": 250}, {\"tileid\": 6, \"duration\": 250},"
    "                                          {\"tileid\": 7, \"duration\": 250}]}]},"
    "   {\"firstgid\": 17, \"source\": \"sets/props.tsj\"}"
    " ],"
    " \"layers\": ["
    "   {\"type\": \"tilelayer\", \"name\": \"ground\", \"width\": 4, \"height\": 3, \"visible\": true,"
    "    \"data\": [0, 0, 0, 0,  0, 4, 6, 0,  1, 1, 1, 1]},"
    "   {\"type\": \"tilelayer\", \"name\": \"decor\", \"width\": 4, \"height\": 3, \"visible\": true, \"encoding\": \"base64\","
    "    \"data\": \"AgAAAAIAAIAAAAAAAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"},"
    "   {\"type\": \"group\", \"name\": \"rules\", \"layers\": ["
    "     {\"type\": \"tilelayer\", \"name\": \"Collision\", \"width\": 4, \"height\": 3, \"visible\": true,"
    "      \"data\": [0, 0, 0, 2,  0, 0, 0, 18,  0, 0, 0, 0]},"
    "     {\"type\": \"tilelayer\", \"name\": \"water\", \"width\": 4, \"height\": 3, \"visible\": true,"
    "      \"properties\": [{\"name\": \"hazard\", \"type\": \"bool\", \"value\": true}],"
    "      \"data\": [9, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0]}]},"
    "   {\"type\": \"objectgroup\", \"name\": \"things\", \"offsetx\": 0, \"offsety\": 0, \"objects\": ["
    "     {\"id\": 1, \"name\": \"hero\", \"type\": \"player\", \"x\": 8, \"y\": 8, \"width\": 0, \"height\": 0, \"point\": true},"
    "     {\"id\": 2, \"name\": \"\", \"class\": \"coin\", \"x\": 32, \"y\": 16, \"width\": 16, \"height\": 16,"
    "      \"properties\": [{\"name\": \"value\", \"type\": \"int\", \"value\": 10}, {\"name\": \"z\", \"type\": \"float\", \"value\": 1.5}]},"
    "     {\"id\": 3, \"gid\": 19, \"x\": 48, \"y\": 48, \"width\": 16, \"height\": 16},"
    "     {\"id\": 4, \"x\": 1, \"y\": 1}"
    "   ]}"
    " ]}";

static void test_tiled(void) {
    OPXScene s;
    CHECK(opx_tiled_parse(&s, "forest", TILED, &OPTIONS));
    CHECK(s.mode == OPX_SCENE_TOPDOWN_25D && s.zoom == 3 && strcmp(s.musicFile, "music/cave.ogg") == 0);
    CHECK(s.hasBackground && s.background[0] == 0x33 && s.background[1] == 0x66 && s.background[2] == 0x99);
    CHECK(strcmp(s.tilesetFile, "tilesets/tiles.png") == 0 && s.tileW == 16 && s.tileSpacing == 1 && s.tileMargin == 2);
    CHECK(s.map.width == 4 && s.map.height == 3 && s.map.tileSize == 16);

    // The bottom layer draws with the map; tile ids count from 0 in the tileset
    CHECK(at(&s, 0, 0)->id == OPX_TILE_NONE && at(&s, 1, 1)->id == 3 && at(&s, 0, 2)->id == 0);
    CHECK(at(&s, 0, 2)->flags == OPX_TILE_BLOCKED);                               // "solid" on tile 0
    CHECK(at(&s, 1, 1)->height == 2 && (at(&s, 1, 1)->flags & OPX_TILE_SLOPE_UP));

    // The Base64 layer above it (with a flipped tile), then water; nothing for the collision layer
    CHECK(s.layerCount == 2);
    CHECK(s.layers[0].tiles[0].id == 1 && s.layers[0].tiles[1].id == 16 && s.layers[0].tiles[3].id == 2);
    CHECK(s.partCount == 1 && s.parts[0].frame == 1 && s.parts[0].flip == OPX_FLIP_X);   // the flipped one, after the 16 of the picture
    CHECK(s.layers[1].tiles[0].id == 8);
    CHECK(s.layers[0].tiles[5].height == 2);                                      // lies on the raised tile

    // The collision layer: solid, unless its tile says what it is (a ladder, from the external set)
    CHECK(at(&s, 3, 0)->flags == OPX_TILE_BLOCKED);
    CHECK(at(&s, 3, 1)->flags == OPX_TILE_LADDER);
    CHECK(at(&s, 3, 0)->id == OPX_TILE_NONE);                                     // and it is not drawn
    CHECK(at(&s, 0, 0)->flags == OPX_TILE_HAZARD);                                // from the layer's property

    CHECK(s.tileset.effectCount == 1 && s.tileset.effects[0].id == 5 && s.tileset.effects[0].frames == 3 &&
          fabsf(s.tileset.effects[0].fps - 4) < 1e-4f);

    CHECK(s.entityCount == 3);                                                    // the nameless one is skipped
    const OPXSceneEntity* hero = entity(&s, "player");
    CHECK(hero && hero->hasPosition && hero->position.x == 8 && hero->position.y == 8 && hero->tileX == 0);
    CHECK(hero && strcmp(opx_entity_prop_string(hero, "name", ""), "hero") == 0);
    const OPXSceneEntity* coin = entity(&s, "coin");
    CHECK(coin && coin->position.x == 40 && coin->position.y == 24 && coin->value == 10 && coin->hasZ && coin->position.z == 1.5f);
    CHECK(coin && opx_entity_prop_number(coin, "width", 0) == 16);
    const OPXSceneEntity* chest = entity(&s, "chest");                            // a tile object: its tile's class
    CHECK(chest && chest->position.x == 56 && chest->position.y == 40);
    opx_scene_free(&s, NULL);

    CHECK(!opx_tiled_parse(&s, "bad", "{\"orientation\": \"orthogonal\", \"infinite\": true, \"width\": 1}", &OPTIONS));
    CHECK(!opx_tiled_parse(&s, "bad", "not json", &OPTIONS));
    CHECK(!opx_tiled_parse(&s, "zip",
        "{\"orientation\": \"orthogonal\", \"width\": 1, \"height\": 1, \"tilewidth\": 16, \"layers\": ["
        "{\"type\": \"tilelayer\", \"width\": 1, \"height\": 1, \"compression\": \"zlib\", \"encoding\": \"base64\", \"data\": \"eJw=\"}]}",
        &OPTIONS));
    CHECK(!opx_tiled_parse(&s, "away",
        "{\"orientation\": \"orthogonal\", \"width\": 1, \"height\": 1, \"tilewidth\": 16, \"tilesets\": ["
        "{\"firstgid\": 1, \"image\": \"tiles.png\", \"tilecount\": 1, \"tilewidth\": 16, \"tileheight\": 16}], \"layers\": []}",
        &OPTIONS));                                                                // the picture is not under assets/
}

// Isometric: objects are measured in tile heights along both sides of the diamond
static void test_tiled_isometric(void) {
    OPXScene s;
    CHECK(opx_tiled_parse(&s, "court",
        "{\"orientation\": \"isometric\", \"width\": 3, \"height\": 2, \"tilewidth\": 64, \"tileheight\": 32, \"tilesets\": ["
        "{\"firstgid\": 1, \"image\": \"../assets/iso.png\", \"imagewidth\": 128, \"imageheight\": 48, \"tilecount\": 2, \"columns\": 2, \"tilewidth\": 64, \"tileheight\": 48}],"
        "\"layers\": [{\"type\": \"tilelayer\", \"width\": 3, \"height\": 2, \"data\": [1,1,2,1,1,1]},"
        "{\"type\": \"objectgroup\", \"objects\": [{\"name\": \"lamp\", \"type\": \"lamp\", \"x\": 80, \"y\": 48, \"point\": true}]}]}", &OPTIONS));
    CHECK(s.mode == OPX_SCENE_ISOMETRIC && s.map.width == 3 && at(&s, 2, 0)->id == 1);
    const OPXSceneEntity* lamp = entity(&s, "lamp");              // 80 / 32 = two and a half tiles along
    CHECK(lamp && lamp->tileX == 2 && lamp->tileY == 1);
    CHECK(lamp && fabsf(lamp->position.x / s.map.tileSize - 2.5f) < 1e-4f && fabsf(lamp->position.y / s.map.tileSize - 1.5f) < 1e-4f);
    opx_scene_free(&s, NULL);
}

// The same small map three times as Tiled writes it: 3 x 2 tiles, one flipped, one turned, one of another set
#define TMX(EXTRA, DATA) \
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- by hand --><map version=\"1.10\" orientation=\"orthogonal\" width=\"3\" height=\"2\" tilewidth=\"16\" tileheight=\"16\"" EXTRA ">" \
    "<properties><property name=\"zoom\" type=\"float\" value=\"2\"/><property name=\"mode\" value=\"topdown25d\"/></properties>" \
    "<tileset firstgid=\"1\" name=\"a\" tilewidth=\"16\" tileheight=\"16\" tilecount=\"16\" columns=\"4\"><image source=\"../assets/a.png\" width=\"64\" height=\"64\"/></tileset>" \
    "<tileset firstgid=\"17\" source=\"more.tsx\"/>" \
    "<layer id=\"1\" name=\"ground\" width=\"3\" height=\"2\">" DATA "</layer>" \
    "<objectgroup id=\"2\" name=\"things\"><object id=\"1\" name=\"Tom &amp; Ada &#233;\" type=\"sign\" x=\"24\" y=\"8\"><properties><property name=\"text\">two\nlines</property>" \
    "<property name=\"lit\" type=\"bool\" value=\"true\"/></properties><point/></object></objectgroup></map>"

static void check_tmx(const char* text, int dx, int dy) {
    OPXScene s;
    CHECK(opx_mapfile_is_tiled(text));
    CHECK(opx_tiled_parse(&s, "xml", text, &OPTIONS));
    if (!s.hasMap) return;
    CHECK(s.zoom == 2 && s.mode == OPX_SCENE_TOPDOWN_25D && s.map.width >= 3 && s.map.height >= 2);
    CHECK(s.pictureCount == 2 && strcmp(s.pictures[1].file, "more.png") == 0 && strcmp(s.tilesetFile, "a.png") == 0);
    CHECK(at(&s, dx, dy)->id == 0 && at(&s, dx + 2, dy)->id == OPX_TILE_NONE && at(&s, dx + 2, dy + 1)->id == 0);
    CHECK(s.partCount == 4);
    if (s.partCount == 4) {
        CHECK(at(&s, dx + 1, dy)->id == 16 && s.parts[0].frame == 1 && s.parts[0].flip == OPX_FLIP_X);
        CHECK(at(&s, dx, dy + 1)->id == 17 && s.parts[1].frame == 2 && s.parts[1].flip == OPX_FLIP_TURN);
        // The animated one of the second set: its two frames follow each other now
        CHECK(at(&s, dx + 1, dy + 1)->id == 18 && s.parts[2].picture == 1 && s.parts[2].frame == 6 && s.parts[3].frame == 2);
        CHECK(s.tileset.effectCount == 1 && s.tileset.effects[0].id == 18 && s.tileset.effects[0].frames == 2 && s.tileset.effects[0].fps == 10);
    }
    CHECK(at(&s, dx + 1, dy + 1)->flags == OPX_TILE_BLOCKED);
    const OPXSceneEntity* sign = entity(&s, "sign");
    CHECK(sign && sign->position.x == 24 + dx * 16 && sign->position.y == 8 + dy * 16);
    CHECK(sign && strcmp(opx_entity_prop_string(sign, "name", ""), "Tom & Ada \xC3\xA9") == 0 && strcmp(opx_entity_prop_string(sign, "text", ""), "two\nlines") == 0);
    opx_scene_free(&s, NULL);
}

static void test_tmx(void) {
    check_tmx(TMX("", "<data encoding=\"csv\">\n1,2147483650,0,\n536870915,21,1\n</data>"), 0, 0);
    check_tmx(TMX("", "<data><tile gid=\"1\"/><tile gid=\"2147483650\"/><tile/><tile gid=\"536870915\"/><tile gid=\"21\"/><tile gid=\"1\"/></data>"), 0, 0);
    check_tmx(TMX("", "<data encoding=\"base64\" compression=\"zlib\">\n   eJxjZGBgYGJgaABSDMwMDAqiQJoRiAEKyAC9\n</data>"), 0, 0);
    check_tmx(TMX("", "<data encoding=\"base64\" compression=\"gzip\">H4sIAAAAAAAC/2NkYGBgYmBoAFIMzAwMCqJAmhGIARoaLisYAAAA</data>"), 0, 0);
    // Infinite: the chunks begin 16 to the left of and above 0
    check_tmx(TMX(" infinite=\"1\"", "<data encoding=\"csv\"><chunk x=\"-16\" y=\"-16\" width=\"1\" height=\"1\">0</chunk>"
                                     "<chunk x=\"0\" y=\"0\" width=\"3\" height=\"2\">1,2147483650,0,536870915,21,1</chunk></data>"), 16, 16);

    OPXScene s;
    CHECK(!opx_tiled_parse(&s, "zstd", TMX("", "<data encoding=\"base64\" compression=\"zstd\">AAAA</data>"), &OPTIONS));
    CHECK(!opx_tiled_parse(&s, "short", TMX("", "<data encoding=\"csv\">1,2</data>"), &OPTIONS));
    // Cut off anywhere it is refused, not read past its end
    static const char whole[] = TMX("", "<data encoding=\"base64\" compression=\"gzip\">H4sIAAAAAAAC/2NkYGBgYmBoAFIMzAwMCqJAmhGIARoaLisYAAAA</data>");
    for (size_t n = 0; n < sizeof(whole) - 1; n += 7) {
        char* part = malloc(n + 1);
        memcpy(part, whole, n);
        part[n] = '\0';
        CHECK(!opx_tiled_parse(&s, "cut", part, &OPTIONS));
        free(part);
    }
}

static void test_flips(void) {
    // a b      every pixel is its letter four times
    // c d
    const unsigned char from[16] = {'a','a','a','a', 'b','b','b','b', 'c','c','c','c', 'd','d','d','d'};
    static const struct { int flip; const char* out; } CASES[] = {
        {0, "abcd"}, {OPX_FLIP_X, "badc"}, {OPX_FLIP_Y, "cdab"}, {OPX_FLIP_TURN, "acbd"},
        {OPX_FLIP_TURN | OPX_FLIP_X, "cadb"},     // a quarter turn to the right
        {OPX_FLIP_TURN | OPX_FLIP_Y, "bdac"}};    // and to the left
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
        unsigned char to[16];
        opx_tile_copy(to, 2, from, 2, 2, 2, CASES[i].flip);
        for (int k = 0; k < 4; k++) CHECK(to[k * 4] == (unsigned char)CASES[i].out[k]);
    }
}

static const char* LDTK =
    "{\"jsonVersion\": \"1.5.3\", \"defaultGridSize\": 16, \"bgColor\": \"#101010\", \"externalLevels\": false,"
    " \"defs\": {"
    "   \"layers\": [{\"uid\": 99, \"identifier\": \"Collision\", \"type\": \"IntGrid\","
    "                 \"intGridValues\": [{\"value\": 1, \"identifier\": \"wall\"}, {\"value\": 2, \"identifier\": \"ladder\"},"
    "                                     {\"value\": 3, \"identifier\": null}]}],"
    "   \"tilesets\": [{\"uid\": 7, \"identifier\": \"Tiles\", \"relPath\": \"../assets/tilesets/cave.png\", \"pxWid\": 64, \"pxHei\": 64,"
    "                   \"tileGridSize\": 16, \"spacing\": 0, \"padding\": 0,"
    "                   \"enumTags\": [{\"enumValueId\": \"OneWay\", \"tileIds\": [5]}]}]"
    " },"
    " \"levels\": ["
    "   {\"identifier\": \"Level_0\", \"pxWid\": 64, \"pxHei\": 48, \"__bgColor\": \"#223344\","
    "    \"fieldInstances\": [{\"__identifier\": \"mode\", \"__type\": \"String\", \"__value\": \"sideview2d\"},"
    "                         {\"__identifier\": \"zoom\", \"__type\": \"Float\", \"__value\": 4}],"
    "    \"layerInstances\": ["
    "      {\"__type\": \"Entities\", \"__identifier\": \"Things\", \"__gridSize\": 16, \"__pxTotalOffsetX\": 0, \"__pxTotalOffsetY\": 0,"
    "       \"entityInstances\": ["
    "         {\"__identifier\": \"Player\", \"px\": [24, 32], \"__pivot\": [0.5, 1], \"width\": 16, \"height\": 16,"
    "          \"fieldInstances\": [{\"__identifier\": \"lives\", \"__type\": \"Int\", \"__value\": 3},"
    "                               {\"__identifier\": \"name\", \"__type\": \"String\", \"__value\": \"Ada\"},"
    "                               {\"__identifier\": \"key\", \"__type\": \"EntityRef\", \"__value\": null}]},"
    "         {\"__identifier\": \"Gem\", \"px\": [48, 16], \"__pivot\": [0, 0], \"width\": 8, \"height\": 8, \"fieldInstances\": []}]},"
    "      {\"__type\": \"Tiles\", \"__identifier\": \"Decor\", \"__gridSize\": 16, \"__tilesetDefUid\": 7, \"visible\": true,"
    "       \"__pxTotalOffsetX\": 0, \"__pxTotalOffsetY\": 0,"
    "       \"gridTiles\": [{\"px\": [0, 0], \"src\": [48, 0], \"f\": 0, \"t\": 3}, {\"px\": [16, 16], \"src\": [16, 16], \"f\": 0, \"t\": 5}]},"
    "      {\"__type\": \"IntGrid\", \"__identifier\": \"Collision\", \"__gridSize\": 16, \"__cWid\": 4, \"__cHei\": 3,"
    "       \"layerDefUid\": 99, \"__tilesetDefUid\": 7, \"visible\": true, \"__pxTotalOffsetX\": 0, \"__pxTotalOffsetY\": 0,"
    "       \"intGridCsv\": [0, 0, 0, 2,  0, 0, 0, 2,  1, 1, 3, 1],"
    "       \"autoLayerTiles\": [{\"px\": [0, 32], \"src\": [0, 0], \"f\": 0, \"t\": 0}, {\"px\": [16, 32], \"src\": [16, 0], \"f\": 0, \"t\": 1}]}"
    "    ]},"
    "   {\"identifier\": \"Cave\", \"pxWid\": 32, \"pxHei\": 16, \"externalRelPath\": \"world/Cave.ldtkl\", \"layerInstances\": null}"
    " ]}";

static void test_ldtk(void) {
    OPXScene s;
    CHECK(opx_ldtk_parse(&s, "world", LDTK, NULL, &OPTIONS));
    CHECK(s.mode == OPX_SCENE_SIDEVIEW_2D && s.zoom == 4);
    CHECK(s.hasBackground && s.background[0] == 0x22 && s.background[2] == 0x44);
    CHECK(strcmp(s.tilesetFile, "tilesets/cave.png") == 0 && s.tileW == 16);
    CHECK(s.map.width == 4 && s.map.height == 3);

    // The bottom layer (the IntGrid's own tiles) draws with the map; Decor above it
    CHECK(at(&s, 0, 2)->id == 0 && at(&s, 1, 2)->id == 1 && at(&s, 0, 0)->id == OPX_TILE_NONE);
    CHECK(s.layerCount == 1 && s.layers[0].tiles[0].id == 3 && s.layers[0].tiles[1 * 4 + 1].id == 5);

    CHECK(at(&s, 0, 2)->flags == OPX_TILE_BLOCKED && at(&s, 3, 0)->flags == OPX_TILE_LADDER);
    CHECK(at(&s, 2, 2)->flags == OPX_TILE_BLOCKED);       // an unnamed value on the "Collision" layer is solid
    CHECK(at(&s, 1, 1)->flags == OPX_TILE_ONEWAY);        // from the enum tag on tile 5

    CHECK(s.entityCount == 2);
    const OPXSceneEntity* hero = entity(&s, "Player");
    CHECK(hero && hero->position.x == 24 && hero->position.y == 24);   // its pivot was its feet
    CHECK(hero && opx_entity_prop_number(hero, "lives", 0) == 3 && strcmp(opx_entity_prop_string(hero, "name", ""), "Ada") == 0);
    const OPXSceneEntity* gem = entity(&s, "Gem");
    CHECK(gem && gem->position.x == 52 && gem->position.y == 20 && gem->tileX == 3 && gem->tileY == 1);
    opx_scene_free(&s, NULL);

    CHECK(opx_ldtk_parse(&s, "world:Cave", LDTK, "Cave", &OPTIONS));   // a level in its own file
    CHECK(s.map.width == 2 && at(&s, 1, 0)->flags == OPX_TILE_BLOCKED && at(&s, 0, 0)->flags == 0);
    opx_scene_free(&s, NULL);

    CHECK(!opx_ldtk_parse(&s, "world", LDTK, "Nowhere", &OPTIONS));
}

int main(void) {
    test_paths_and_names();
    test_tiled();
    test_tiled_isometric();
    test_ldtk();
    test_tmx();
    test_flips();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
