#include "opxium/screen.h"
#include "opxium/engine.h"
#include "opxium/shortcuts.h"
#include "vk_util.h"
#include "save_picture.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// How a frame is put together:
//   1. With lamps or a dark ambient: the light is drawn into a picture of its own, at half size, and
//      queued as a sprite that multiplies what lies under OPX_LAYER_OVERLAY.
//   2. The world, and then the UI, straight to the window; or, with screen effects, into one of two
//      pictures, which the effects draw from one to the other until the last draws to the window.

#define LIGHT_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT   // lamps add up past white before they are used
#define SHAPE_MOST   512
#define SOAK         0.6f    // how far, in tiles, light goes into a wall, so that its face is lit

typedef struct { float pos[2], local[2], color[3]; } LightVertex;

// ── What the game asks for ────────────────────────────────────────────────────

void opx_ambient(OpxiumEngine* engine, uint32_t color) { engine->screen.ambient = color & 0xFFFFFF; }

static void add_light(OpxiumEngine* engine, OPXLight light) {
    OPXScreen* s = &engine->screen;
    if (light.radius <= 0.0f || light.strength <= 0.0f) return;
    if (s->lightCount == s->lightCapacity) {
        int bigger = s->lightCapacity ? s->lightCapacity * 2 : 32;
        OPXLight* grown = realloc(s->lights, sizeof(OPXLight) * (size_t)bigger);
        if (!grown) return;
        s->lights = grown;
        s->lightCapacity = bigger;
    }
    light.view = engine->viewNow;
    s->lights[s->lightCount++] = light;
}

void opx_light(OpxiumEngine* engine, Vec3 at, float radius, uint32_t color, float strength) {
    add_light(engine, (OPXLight){.at = at, .radius = radius, .strength = strength, .color = color});
}

void opx_light_through(OpxiumEngine* engine, Vec3 at, float radius, uint32_t color, float strength) {
    add_light(engine, (OPXLight){.at = at, .radius = radius, .strength = strength, .color = color, .through = true});
}

void opx_light_heights(OpxiumEngine* engine, bool on) { engine->screen.heights = on; }

void opx_light_walls(OpxiumEngine* engine, const OPXTilemap* map, uint8_t flags) {
    engine->screen.walls = map;
    engine->screen.wallFlags = map ? flags : OPX_TILE_BLOCKED;
}

static void add_effect(OpxiumEngine* engine, OPXShaderHandle shader, const float params[4], bool all) {
    OPXScreen* s = &engine->screen;
    if (shader.id == OPX_DEFAULT_SHADER.id) return;   // it did not load, which has been said
    if (s->effectCount == OPX_MAX_SCREEN_EFFECTS) {
        fprintf(stderr, "[Opxium Screen] At most %d screen effects a frame\n", OPX_MAX_SCREEN_EFFECTS);
        return;
    }
    s->effects[s->effectCount].shader = shader;
    s->effects[s->effectCount].all = all;
    for (int i = 0; i < 4; i++) s->effects[s->effectCount].params[i] = params ? params[i] : 0.0f;
    s->effectCount++;
}

void opx_screen_effect(OpxiumEngine* engine, OPXShaderHandle shader, const float params[4]) { add_effect(engine, shader, params, false); }
void opx_screen_effect_all(OpxiumEngine* engine, OPXShaderHandle shader, const float params[4]) { add_effect(engine, shader, params, true); }

void opx_draw_shadow(OpxiumEngine* engine, Vec3 feet, float width, float strength) {
    OPXScreen* s = &engine->screen;
    if (!engine->spritesReady) return;
    if (s->blob.id == OPX_INVALID_TEXTURE.id) {
        enum { N = 64 };
        static unsigned char pixels[N * N * 4];
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float dx = ((float)x + 0.5f) / (N * 0.5f) - 1.0f, dy = ((float)y + 0.5f) / (N * 0.5f) - 1.0f;
                float left = fmaxf(1.0f - dx * dx - dy * dy, 0.0f);
                pixels[(y * N + x) * 4 + 3] = (unsigned char)(255.0f * left);
            }
        s->blob = opx_texture_create(&engine->sprites, N, N, pixels);
        if (s->blob.id == OPX_INVALID_TEXTURE.id) return;
    }
    const OPXCamera* cam = &engine->camera;
    const Vec2 at = opx_camera_world_to_screen(cam, feet);
    OPXSpriteDraw d = opx_sprite(s->blob, at.x, at.y);
    float across = width * cam->zoom;
    if (cam->projection == OPX_PROJ_ISO) across *= cam->isoTileW / cam->tileSize * 0.7f;
    d.size  = vec2(across, across * 0.5f);
    d.color[0] = d.color[1] = d.color[2] = 0;
    d.color[3] = (uint8_t)(opx_clamp01(strength) * 255.0f);
    d.layer = OPX_LAYER_OBJECTS;
    d.depth = opx_camera_depth(cam, feet) - 0.01f;
    opx_sprite_draw(&engine->sprites, &d);
}

// ── How far light reaches ─────────────────────────────────────────────────────

// What stops a lamp: tiles with one of the flags, and ground higher than this
typedef struct { uint8_t flags; float above; } Stops;

static bool stops(const OPXTilemap* map, Stops what, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t && ((t->flags & what.flags) != 0 || (float)t->height > what.above);
}

// How far light goes from `from` along `dir` (length 1), in tiles, stepping from tile to tile. The
// tile the lamp itself is in never stops it: a torch hangs on a wall.
static float reach(const OPXTilemap* map, Stops flags, Vec2 from, Vec2 dir, float most) {
    int x = (int)floorf(from.x), y = (int)floorf(from.y);
    const int sx = dir.x > 0 ? 1 : -1, sy = dir.y > 0 ? 1 : -1;
    const float dx = fabsf(dir.x) > 1e-9f ? fabsf(1.0f / dir.x) : FLT_MAX;
    const float dy = fabsf(dir.y) > 1e-9f ? fabsf(1.0f / dir.y) : FLT_MAX;
    float nx = dx == FLT_MAX ? FLT_MAX : (dir.x > 0 ? (float)(x + 1) - from.x : from.x - (float)x) * dx;
    float ny = dy == FLT_MAX ? FLT_MAX : (dir.y > 0 ? (float)(y + 1) - from.y : from.y - (float)y) * dy;
    float end = most;
    bool inside = false;
    for (;;) {
        float t;
        if (nx < ny) { t = nx; nx += dx; x += sx; } else { t = ny; ny += dy; y += sy; }
        if (t >= end) return end;
        bool wall = stops(map, flags, x, y);
        if (inside && !wall) return t;            // out at the other side: no light there
        if (!inside && wall) { inside = true; end = fminf(end, t + SOAK); }
    }
}

static int by_angle(const void* a, const void* b) {
    const float x = *(const float*)a, y = *(const float*)b;
    return (x > y) - (x < y);
}

static int light_shape(const OPXTilemap* map, Stops flags, Vec2 at, float radius, Vec2* out, int most) {
    enum { EVEN = 48 };
    if (radius <= 0.0f || most < 3) return 0;
    if (most > SHAPE_MOST) most = SHAPE_MOST;
    float angles[SHAPE_MOST];
    int count = most < EVEN ? most : EVEN;
    for (int i = 0; i < count; i++) angles[i] = (float)i * OPX_TAU / (float)count - OPX_PI;

    const bool walls = map && map->tiles && map->tileSize > 0.0f;
    const float size = walls ? map->tileSize : 1.0f;
    const Vec2 from = vec2_scale(at, 1.0f / size);
    const float r = radius / size;
    if (walls) {
        // Shadows start at the corners of walls, so a ray goes to either side of each
        const int x0 = (int)fmaxf(floorf(from.x - r), 0), x1 = (int)fminf(ceilf(from.x + r), (float)map->width);
        const int y0 = (int)fmaxf(floorf(from.y - r), 0), y1 = (int)fminf(ceilf(from.y + r), (float)map->height);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                int solid = stops(map, flags, x - 1, y - 1) + stops(map, flags, x, y - 1) + stops(map, flags, x - 1, y) + stops(map, flags, x, y);
                bool straight = solid == 2 && stops(map, flags, x - 1, y - 1) != stops(map, flags, x, y);
                if (solid == 0 || solid == 4 || straight || count + 2 > most) continue;
                const Vec2 to = vec2_sub(vec2((float)x, (float)y), from);
                if (vec2_len(to) > r || vec2_len(to) < 1e-4f) continue;
                const float a = atan2f(to.y, to.x);
                angles[count++] = a - 0.0008f;
                angles[count++] = a + 0.0008f;
            }
        qsort(angles, (size_t)count, sizeof(float), by_angle);
    }
    for (int i = 0; i < count; i++) {
        const Vec2 dir = vec2_from_angle(angles[i]);
        const float far_ = walls ? reach(map, flags, from, dir, r) : r;
        out[i] = vec2_add(at, vec2_scale(dir, far_ * size));
    }
    return count;
}

int opx_light_shape(const OPXTilemap* map, uint8_t flags, Vec2 at, float radius, Vec2* out, int most) {
    return light_shape(map, (Stops){flags, FLT_MAX}, at, radius, out, most);
}

// ── Pictures to draw into ─────────────────────────────────────────────────────

static void drop_target(OpxiumEngine* engine, OPXScreenTarget* t) {
    VkDevice d = engine->device;
    if (t->framebuffer) vkDestroyFramebuffer(d, t->framebuffer, NULL);
    if (t->view) vkDestroyImageView(d, t->view, NULL);
    if (t->image) vkDestroyImage(d, t->image, NULL);
    if (t->memory) vkFreeMemory(d, t->memory, NULL);
    const VkDescriptorSet set = t->set;   // used again for the next one
    memset(t, 0, sizeof(*t));
    t->set = set;
}

static bool make_target(OpxiumEngine* engine, OPXScreenTarget* t, VkFormat format, VkExtent2D extent, VkRenderPass pass) {
    VkDevice d = engine->device;
    t->extent = extent;
    VkImageCreateInfo image = {0};
    image.sType       = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType   = VK_IMAGE_TYPE_2D;
    image.format      = format;
    image.extent      = (VkExtent3D){extent.width, extent.height, 1};
    image.mipLevels   = 1;
    image.arrayLayers = 1;
    image.samples     = VK_SAMPLE_COUNT_1_BIT;
    image.tiling      = VK_IMAGE_TILING_OPTIMAL;
    image.usage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                        (pass == engine->screen.scenePass ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    if (vkCreateImage(d, &image, NULL, &t->image) != VK_SUCCESS) return false;

    VkMemoryRequirements needs;
    vkGetImageMemoryRequirements(d, t->image, &needs);
    VkMemoryAllocateInfo memory = {0};
    memory.sType          = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    memory.allocationSize = needs.size;
    if (!opx_vk_find_memory_type(engine->physicalDevice, needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &memory.memoryTypeIndex) ||
        vkAllocateMemory(d, &memory, NULL, &t->memory) != VK_SUCCESS || vkBindImageMemory(d, t->image, t->memory, 0) != VK_SUCCESS)
        return false;

    VkImageViewCreateInfo view = {0};
    view.sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image            = t->image;
    view.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    view.format           = format;
    view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(d, &view, NULL, &t->view) != VK_SUCCESS) return false;

    VkFramebufferCreateInfo fb = {0};
    fb.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass      = pass;
    fb.attachmentCount = 1;
    fb.pAttachments    = &t->view;
    fb.width           = extent.width;
    fb.height          = extent.height;
    fb.layers          = 1;
    return vkCreateFramebuffer(d, &fb, NULL, &t->framebuffer) == VK_SUCCESS &&
           opx_sprites_make_set(&engine->sprites, t->view, engine->screen.smooth, &t->set);
}

static bool make_smooth(OpxiumEngine* engine) {
    if (engine->screen.smooth) return true;
    VkSamplerCreateInfo info = {0};
    info.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter    = info.minFilter = VK_FILTER_LINEAR;
    info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    return vkCreateSampler(engine->device, &info, NULL, &engine->screen.smooth) == VK_SUCCESS;
}

static bool make_light_pipeline(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    VkDevice d = engine->device;
    if (s->pipeline) return true;
    if (!s->layout) {
        VkPushConstantRange push = {VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2};
        VkPipelineLayoutCreateInfo info = {0};
        info.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges    = &push;
        if (vkCreatePipelineLayout(d, &info, NULL, &s->layout) != VK_SUCCESS) return false;
    }
    char vertPath[OPX_PATH_MAX], fragPath[OPX_PATH_MAX];
    if (!opx_engine_resource_path("build/shaders/light.vert.spv", vertPath, sizeof(vertPath)) ||
        !opx_engine_resource_path("build/shaders/light.frag.spv", fragPath, sizeof(fragPath)))
        return false;
    VkShaderModule vert = opx_vk_load_shader(d, vertPath), frag = opx_vk_load_shader(d, fragPath);

    VkPipelineShaderStageCreateInfo stages[2] = {
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vert, .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = frag, .pName = "main"},
    };
    VkVertexInputBindingDescription binding = {0, sizeof(LightVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(LightVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(LightVertex, local)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LightVertex, color)},
    };
    VkPipelineVertexInputStateCreateInfo input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding, .vertexAttributeDescriptionCount = 3, .pVertexAttributeDescriptions = attributes};
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_CLOCKWISE, .lineWidth = 1.0f};
    VkPipelineMultisampleStateCreateInfo msaa = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    // Lamps add up; the alpha stays as it was cleared
    VkPipelineColorBlendAttachmentState add = {
        .blendEnable = VK_TRUE, .srcColorBlendFactor = VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .colorBlendOp = VK_BLEND_OP_ADD, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .alphaBlendOp = VK_BLEND_OP_ADD, .colorWriteMask = 0xF};
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &add};
    VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = states};
    VkGraphicsPipelineCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = stages, .pVertexInputState = &input,
        .pInputAssemblyState = &assembly, .pViewportState = &viewport, .pRasterizationState = &raster, .pMultisampleState = &msaa,
        .pColorBlendState = &blend, .pDynamicState = &dynamic, .layout = s->layout, .renderPass = s->lightPass};
    bool ok = vert && frag && vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &info, NULL, &s->pipeline) == VK_SUCCESS;
    if (vert) vkDestroyShaderModule(d, vert, NULL);
    if (frag) vkDestroyShaderModule(d, frag, NULL);
    return ok;
}

static bool light_ready(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    if (s->light.framebuffer) return true;
    const VkExtent2D full = engine->swapchain.extent, half = {(full.width + 1) / 2, (full.height + 1) / 2};
    if (!make_smooth(engine) ||
        (!s->lightPass && !opxium_render_pass_make(engine->device, LIGHT_FORMAT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, &s->lightPass)) ||
        !make_light_pipeline(engine) || !make_target(engine, &s->light, LIGHT_FORMAT, half, s->lightPass)) {
        drop_target(engine, &s->light);
        return false;
    }
    if (s->lightTexture.id == OPX_INVALID_TEXTURE.id)
        s->lightTexture = opx_texture_adopt(&engine->sprites, s->light.set, (int)half.width, (int)half.height);
    return s->lightTexture.id != OPX_INVALID_TEXTURE.id;
}

static bool scene_ready(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    if (s->scene[1].framebuffer) return true;
    const VkFormat format = engine->swapchain.imageFormat;
    if (make_smooth(engine) &&
        (s->scenePass || opxium_render_pass_make(engine->device, format, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, &s->scenePass)) &&
        make_target(engine, &s->scene[0], format, engine->swapchain.extent, s->scenePass) &&
        make_target(engine, &s->scene[1], format, engine->swapchain.extent, s->scenePass))
        return true;
    drop_target(engine, &s->scene[0]);
    drop_target(engine, &s->scene[1]);
    return false;
}

static void give_up(OPXScreen* s, const char* what) {
    if (!s->failed) fprintf(stderr, "[Opxium Screen] %s cannot be used on this device; going on without\n", what);
    s->failed = true;
}

// ── A frame ───────────────────────────────────────────────────────────────────

void opx_screen_init(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    memset(s, 0, sizeof(*s));
    s->ambient = 0xFFFFFF;
    s->wallFlags = OPX_TILE_BLOCKED;
    s->blob = s->lightTexture = OPX_INVALID_TEXTURE;
}

void opx_screen_clear(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    s->beforeCount = 0;
    for (int i = 0; i < s->lightCount && s->beforeCount < OPX_MAX_LAMPS_KEPT; i++) if (s->lights[i].view == 0) s->before[s->beforeCount++] = s->lights[i];
    s->lightCount = s->effectCount = 0;
}

void opx_light_on(const OpxiumEngine* engine, OPXSpriteDraw* sprite, Vec3 at) {
    const OPXScreen* s = &engine->screen;
    Vec2 sum = vec2(0, 0);
    float all = 0;
    const Vec2 here = opx_world_to_screen(engine, at);
    for (int i = 0; i < s->beforeCount; i++) {
        const OPXLight* l = &s->before[i];
        const float away = vec2_dist(vec2(l->at.x, l->at.y), vec2(at.x, at.y)) / fmaxf(l->radius, 1);
        if (away >= 1) continue;
        const float strength = l->strength * (1 - away) * (1 - away);
        const Vec2 to = vec2_sub(opx_world_to_screen(engine, l->at), here);
        sum = vec2_add(sum, vec2_scale(vec2_norm(to), strength * fminf(away * 4, 1)));   // right above it comes from nowhere
        all += strength;
    }
    sprite->params[0] = sprite->flipX ? -sum.x : sum.x;
    sprite->params[1] = sprite->flipY ? -sum.y : sum.y;
    sprite->params[2] = 0.6f;               // how high above the picture the light is
    sprite->params[3] = fminf(all, 1);      // how much of it there is
}

void opx_see_through(const OpxiumEngine* engine, OPXSpriteDraw* sprite, Vec3 feet) {
    const float front = opx_camera_depth(&engine->camera, feet);
    float hidden = 0;
    for (int i = 0; i < engine->inSightCount; i++) {
        if (opx_camera_depth(&engine->camera, engine->inSight[i]) >= front) continue;   // in front of it
        const Vec2 who = opx_world_to_screen(engine, engine->inSight[i]);
        const float left = sprite->pos.x - sprite->origin.x * sprite->size.x, top = sprite->pos.y - sprite->origin.y * sprite->size.y;
        const float soft = 12 * engine->camera.zoom;   // it does not go all at once
        const float in = fminf(fminf(who.x - left, left + sprite->size.x - who.x), fminf(who.y - top, top + sprite->size.y - who.y));
        hidden = fmaxf(hidden, opx_clamp01(in / soft + 0.5f));
    }
    sprite->color[3] = (uint8_t)((float)sprite->color[3] * (1 - 0.65f * hidden));
}

static void light_color(const OpxiumEngine* engine, uint32_t rgb, float strength, float out[3]) {
    const int bytes[3] = {(rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF};
    for (int i = 0; i < 3; i++)
        out[i] = (engine->sprites.srgbTarget ? engine->sprites.srgbTable[bytes[i]] : (float)bytes[i] / 255.0f) * strength;
}

static bool room_for(OpxiumEngine* engine, uint32_t frame, uint32_t count) {
    OPXScreen* s = &engine->screen;
    if (count <= s->vertices[frame].capacity) return true;
    uint32_t bigger = s->vertices[frame].capacity ? s->vertices[frame].capacity : 4096;
    while (bigger < count) bigger *= 2;
    if (s->vertices[frame].buffer) vkDestroyBuffer(engine->device, s->vertices[frame].buffer, NULL);   // unmaps nothing in use:
    if (s->vertices[frame].memory) vkFreeMemory(engine->device, s->vertices[frame].memory, NULL);      // the GPU is done with it
    memset(&s->vertices[frame], 0, sizeof(s->vertices[frame]));
    const VkDeviceSize size = sizeof(LightVertex) * (VkDeviceSize)bigger;
    if (!opx_vk_create_buffer(engine->device, engine->physicalDevice, size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              &s->vertices[frame].buffer, &s->vertices[frame].memory))
        return false;
    if (vkMapMemory(engine->device, s->vertices[frame].memory, 0, size, 0, &s->vertices[frame].mapped) != VK_SUCCESS) return false;
    s->vertices[frame].capacity = bigger;
    return true;
}

// The lamps of one view, seen through its camera, which is the engine's now
static void build_lights(OpxiumEngine* engine, uint32_t frame, int view, int from) {
    OPXScreen* s = &engine->screen;
    LightVertex* v = s->vertices[frame].mapped;
    const OPXTilemap* map = s->walls ? s->walls : engine->sceneLoaded && engine->scene.hasMap ? &engine->scene.map : NULL;
    const OPXCamera* cam = &engine->camera;
    for (int i = from; i < s->lightCount; i++) {
        const OPXLight* l = &s->lights[i];
        if (l->view != view) continue;
        Vec2 shape[SHAPE_MOST];
        const int n = light_shape(l->through ? NULL : map, (Stops){s->wallFlags, s->heights ? l->at.z + 1.0f : FLT_MAX}, vec2(l->at.x, l->at.y), l->radius, shape, SHAPE_MOST);
        float color[3];
        light_color(engine, l->color, l->strength, color);
        const Vec2 middle = opx_camera_world_to_screen(cam, l->at);
        for (int k = 0; k < n; k++) {
            const Vec2 ends[2] = {shape[k], shape[(k + 1) % n]};
            v[s->vertexCount++] = (LightVertex){{middle.x, middle.y}, {0, 0}, {color[0], color[1], color[2]}};
            for (int e = 0; e < 2; e++) {
                const Vec2 p = opx_camera_world_to_screen(cam, vec3(ends[e].x, ends[e].y, l->at.z));
                v[s->vertexCount++] = (LightVertex){{p.x, p.y}, {(ends[e].x - l->at.x) / l->radius, (ends[e].y - l->at.y) / l->radius},
                                                    {color[0], color[1], color[2]}};
            }
        }
    }
}

void opx_screen_prepare(OpxiumEngine* engine, uint32_t frame) {
    OPXScreen* s = &engine->screen;
    (void)frame;
    s->lit = engine->spritesReady && s->lightsBuilt;
    s->lightsBuilt = false;
}

// The lamps of every view are in one buffer, one after the other. It has to be large enough from the
// start, and how many lamps come is only known at the end, so it grows by making it again: what is there
// is copied over.
static bool grow_lights(OpxiumEngine* engine, uint32_t frame, uint32_t count) {
    OPXScreen* s = &engine->screen;
    if (count <= s->vertices[frame].capacity) return true;
    LightVertex* kept = s->vertexCount ? malloc(sizeof(LightVertex) * s->vertexCount) : NULL;
    if (s->vertexCount && !kept) return false;
    if (kept) memcpy(kept, s->vertices[frame].mapped, sizeof(LightVertex) * s->vertexCount);
    const bool ok = room_for(engine, frame, count);
    if (ok && kept) memcpy(s->vertices[frame].mapped, kept, sizeof(LightVertex) * s->vertexCount);
    if (!ok) { s->vertices[frame].capacity = 0; s->vertexCount = 0; }
    free(kept);
    return ok;
}

void opx_screen_view_end(OpxiumEngine* engine, int view) {
    OPXScreen* s = &engine->screen;
    const uint32_t frame = engine->currentFrame;
    if (view == 0) s->vertexCount = 0;
    s->viewEnds[view] = s->vertexCount;
    if (s->ambient == 0xFFFFFF) return;   // lamps cannot be seen at noon
    if (!light_ready(engine)) { give_up(s, "Light"); return; }
    int count = 0;
    for (int i = 0; i < s->lightCount; i++) count += s->lights[i].view == view;
    if (count > 0 && grow_lights(engine, frame, s->vertexCount + (uint32_t)count * SHAPE_MOST * 3)) build_lights(engine, frame, view, 0);
    s->viewEnds[view] = s->vertexCount;
    s->lightsBuilt = true;
    OPXSpriteDraw d = opx_sprite(s->lightTexture, 0, 0);
    d.origin = vec2(0, 0);
    if (engine->viewCount > 1) {   // the part of the light that is this view's
        const OPXRect window = engine->sprites.views[0].part, part = engine->sprites.views[view + 1].part;
        const float w = (float)s->light.extent.width / window.w, h = (float)s->light.extent.height / window.h;
        d.src = (OPXRect){part.x * w, part.y * h, part.w * w, part.h * h};
    }
    d.size   = vec2(engine->sprites.screenWidth, engine->sprites.screenHeight);
    d.blend  = OPX_BLEND_MULTIPLY;
    d.layer  = OPX_LAYER_OVERLAY;
    d.depth  = -FLT_MAX;
    opx_sprite_draw(&engine->sprites, &d);
}

static void ready_to(VkCommandBuffer cmd, VkImage image, bool draw) {
    VkImageMemoryBarrier b = {0};
    b.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image               = image;
    b.subresourceRange    = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (draw) {   // what was in it can go, once the last frame has finished reading it
        b.oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    } else {
        b.oldLayout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        b.newLayout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    }
}

static void begin_pass(VkCommandBuffer cmd, VkRenderPass pass, VkFramebuffer framebuffer, VkExtent2D extent, const float color[4]) {
    VkClearValue clear = {{{color[0], color[1], color[2], color[3]}}};
    VkRenderPassBeginInfo info = {0};
    info.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass        = pass;
    info.framebuffer       = framebuffer;
    info.renderArea.extent = extent;
    info.clearValueCount   = 1;
    info.pClearValues      = &clear;
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
}

static void record_light(OpxiumEngine* engine, VkCommandBuffer cmd) {
    OPXScreen* s = &engine->screen;
    float ambient[4] = {0, 0, 0, 1};
    light_color(engine, s->ambient, 1.0f, ambient);
    ready_to(cmd, s->light.image, true);
    begin_pass(cmd, s->lightPass, s->light.framebuffer, s->light.extent, ambient);
    if (s->vertexCount > 0) {
        const VkDeviceSize offset = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->pipeline);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s->vertices[engine->currentFrame].buffer, &offset);
        const OPXSpriteRenderer* r = &engine->sprites;
        const int views = engine->viewCount > 1 ? engine->viewCount : 1;
        const float w = (float)s->light.extent.width / r->views[0].part.w, h = (float)s->light.extent.height / r->views[0].part.h;
        uint32_t from = 0;
        for (int i = 0; i < views; i++) {
            const OPXRect part = r->views[views > 1 ? i + 1 : 0].part;
            const float size[2] = {part.w, part.h};
            const VkViewport viewport = {part.x * w, part.y * h, part.w * w, part.h * h, 0, 1};
            const int32_t x = (int32_t)(part.x * w), y = (int32_t)(part.y * h);
            const int32_t x1 = (int32_t)fminf(ceilf((part.x + part.w) * w), (float)s->light.extent.width), y1 = (int32_t)fminf(ceilf((part.y + part.h) * h), (float)s->light.extent.height);
            const VkRect2D scissor = {{x, y}, {(uint32_t)(x1 > x ? x1 - x : 0), (uint32_t)(y1 > y ? y1 - y : 0)}};
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            vkCmdSetScissor(cmd, 0, 1, &scissor);
            vkCmdPushConstants(cmd, s->layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(size), size);
            if (s->viewEnds[i] > from) vkCmdDraw(cmd, s->viewEnds[i] - from, 1, from, 0);
            from = s->viewEnds[i];
        }
    }
    vkCmdEndRenderPass(cmd);
    ready_to(cmd, s->light.image, false);
}

void opx_screen_record(OpxiumEngine* engine, VkCommandBuffer cmd, uint32_t imageIndex) {
    OPXScreen* s = &engine->screen;
    const VkExtent2D extent = engine->swapchain.extent;
    const float black[4] = {0, 0, 0, 1};
    if (s->lit) record_light(engine, cmd);

    int order[OPX_MAX_SCREEN_EFFECTS + 1], count = 0, underUi = 0;
    const bool picture = engine->savePicture[0] != '\0';   // a plain copy at the end, so that what is before it can be kept
    s->picture = VK_NULL_HANDLE;
    if (engine->spritesReady && (s->effectCount > 0 || picture)) {
        if (scene_ready(engine)) {
            for (int i = 0; i < s->effectCount; i++) if (!s->effects[i].all) order[count++] = i;
            if (picture) { s->picture = s->scene[count % 2].image; order[count++] = -1; }
            underUi = count;
            for (int i = 0; i < s->effectCount; i++) if (s->effects[i].all) order[count++] = i;
        } else give_up(s, "Screen effects");
    }

    // Step 0 draws the world, and step k does effect k - 1 on what step k - 1 drew. The UI goes on
    // top of the last step before the effects that are over it too.
    for (int step = 0; step <= count; step++) {
        const bool last = step == count;
        OPXScreenTarget* to = &s->scene[step % 2];
        if (!last) ready_to(cmd, to->image, true);
        begin_pass(cmd, last ? engine->renderer.renderPass : s->scenePass, last ? engine->renderer.framebuffers[imageIndex] : to->framebuffer,
                   extent, step == 0 ? engine->clearColor : black);
        if (step == 0) {
            if (engine->spritesReady) opx_sprites_record(&engine->sprites, cmd, extent);
        } else {
            const int e = order[step - 1];
            static const float none[4] = {0};
            opx_sprites_record_picture(&engine->sprites, cmd, extent, s->scene[(step - 1) % 2].set,
                                       e < 0 ? OPX_DEFAULT_SHADER : s->effects[e].shader, e < 0 ? none : s->effects[e].params);
        }
        if (step == underUi && engine->uiReady) opx_uirender_record(&engine->uiRenderer, cmd, extent);
        vkCmdEndRenderPass(cmd);
        if (!last) ready_to(cmd, to->image, false);
        if (!last && to->image == s->picture && step == underUi - 1) opx_save_picture_record(engine, cmd);
    }
}

void opx_screen_resized(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    drop_target(engine, &s->light);
    drop_target(engine, &s->scene[0]);
    drop_target(engine, &s->scene[1]);
}

void opx_screen_destroy(OpxiumEngine* engine) {
    OPXScreen* s = &engine->screen;
    VkDevice d = engine->device;
    vkDeviceWaitIdle(d);
    opx_screen_resized(engine);
    for (int i = 0; i < OPX_SPRITE_FRAMES; i++) {
        if (s->vertices[i].buffer) vkDestroyBuffer(d, s->vertices[i].buffer, NULL);
        if (s->vertices[i].memory) vkFreeMemory(d, s->vertices[i].memory, NULL);
    }
    if (s->pipeline) vkDestroyPipeline(d, s->pipeline, NULL);
    if (s->layout) vkDestroyPipelineLayout(d, s->layout, NULL);
    if (s->lightPass) vkDestroyRenderPass(d, s->lightPass, NULL);
    if (s->scenePass) vkDestroyRenderPass(d, s->scenePass, NULL);
    if (s->smooth) vkDestroySampler(d, s->smooth, NULL);
    free(s->lights);
    memset(s, 0, sizeof(*s));
}
