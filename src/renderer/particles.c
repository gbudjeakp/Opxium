#include "opxium/particles.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

bool opx_particles_create(OPXParticles* ps, int capacity) {
    memset(ps, 0, sizeof(*ps));
    ps->seed = 1;
    if (capacity <= 0) return false;
    ps->items = malloc(sizeof(OPXParticle) * (size_t)capacity);
    if (!ps->items) return false;
    ps->capacity = capacity;
    return true;
}

void opx_particles_destroy(OPXParticles* ps) {
    free(ps->items);
    memset(ps, 0, sizeof(*ps));
}

void opx_particles_clear(OPXParticles* ps) { ps->count = 0; }

// ── Throwing ──────────────────────────────────────────────────────────────────

// 0 to 1 (splitmix32, so that any seed will do, 0 included)
static float random01(OPXParticles* ps) {
    uint32_t z = (ps->seed += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x21F0AAADu;
    z = (z ^ (z >> 15)) * 0x735A2D97u;
    z ^= z >> 15;
    return (float)(z >> 8) / 16777216.0f;
}

static float pick(OPXParticles* ps, OPXRange range) {
    float t = random01(ps);   // always drawn, so a changed range does not change the other numbers
    return range.max > range.min ? range.min + (range.max - range.min) * t : range.min;
}

static float around(OPXParticles* ps, float reach) { return (random01(ps) * 2.0f - 1.0f) * reach; }

static bool no_color(const uint8_t c[4]) { return !c[0] && !c[1] && !c[2] && !c[3]; }

int opx_particles_burst(OPXParticles* ps, const OPXParticleStyle* style, Vec3 at, int count) {
    int thrown = 0;
    for (; thrown < count && ps->count < ps->capacity; thrown++) {
        OPXParticle* p = &ps->items[ps->count++];
        memset(p, 0, sizeof(*p));
        p->style = *style;
        if (no_color(p->style.from)) memset(p->style.from, 255, 4);
        if (no_color(p->style.to)) memcpy(p->style.to, p->style.from, 3);

        p->position.x = at.x + around(ps, style->area.x);
        p->position.y = at.y + around(ps, style->area.y);
        p->position.z = at.z + around(ps, style->area.z);
        float angle = style->angle + around(ps, style->spread * 0.5f);
        float speed = pick(ps, style->speed);
        p->velocity = vec3(cosf(angle) * speed, sinf(angle) * speed, pick(ps, style->rise));
        p->life     = pick(ps, style->life);
        p->size     = pick(ps, style->size);
        p->rotation = pick(ps, style->turn);
        p->spin     = pick(ps, style->spin);
        if (p->life <= 0.0f) p->life = 1.0f;
        if (p->size <= 0.0f) p->size = style->art ? (float)style->art->frameW : 1.0f;
    }
    return thrown;
}

void opx_particles_stream(OPXParticles* ps, const OPXParticleStyle* style, Vec3 at, float perSecond,
                          float* owed, float dt) {
    if (perSecond <= 0.0f || dt <= 0.0f) return;
    *owed += perSecond * dt;
    float whole = floorf(*owed);
    *owed -= whole;
    opx_particles_burst(ps, style, at, whole < (float)ps->capacity ? (int)whole : ps->capacity);
}

// ── Moving ────────────────────────────────────────────────────────────────────

static float ground_at(const OPXParticles* ps, float x, float y) {
    if (!ps->map) return 0.0f;
    int tx = (int)floorf(x / ps->map->tileSize), ty = (int)floorf(y / ps->map->tileSize);
    if (tx < 0 || ty < 0 || tx >= ps->map->width || ty >= ps->map->height) return 0.0f;
    return (float)ps->map->tiles[ty * ps->map->width + tx].height;
}

static void move(const OPXParticles* ps, OPXParticle* p, float dt) {
    const OPXParticleStyle* s = &p->style;
    float slow = s->drag > 0.0f ? expf(-s->drag * dt) : 1.0f;
    float before = p->position.z;
    p->velocity.x = (p->velocity.x + s->push.x * dt) * slow;
    p->velocity.y = (p->velocity.y + s->push.y * dt) * slow;
    p->velocity.z = (p->velocity.z - s->gravity * dt) * slow;
    p->position   = vec3_add(p->position, vec3_scale(p->velocity, dt));
    p->rotation  += p->spin * dt;

    if (!s->lands || p->velocity.z > 0.0f) return;
    // Only what came from above lands; what flew into the side of a cliff is behind it
    float ground = ground_at(ps, p->position.x, p->position.y);
    if (p->position.z > ground || before < ground) return;
    p->position.z = ground;
    p->velocity   = vec3(p->velocity.x * s->bounce, p->velocity.y * s->bounce, -p->velocity.z * s->bounce);
    p->spin      *= s->bounce;
}

void opx_particles_update(OPXParticles* ps, float dt) {
    if (dt <= 0.0f) return;
    // Close the gaps without changing the order, or see-through ones would flicker
    int kept = 0;
    for (int i = 0; i < ps->count; i++) {
        OPXParticle* p = &ps->items[i];
        p->age += dt;
        if (p->age >= p->life) continue;
        move(ps, p, dt);
        if (kept != i) ps->items[kept] = *p;
        kept++;
    }
    ps->count = kept;
}

// ── Drawing ───────────────────────────────────────────────────────────────────

void opx_particles_draw(const OPXParticles* ps, OPXSpriteRenderer* r, const OPXCamera* cam) {
    for (int i = 0; i < ps->count; i++) {
        const OPXParticle* p = &ps->items[i];
        const OPXParticleStyle* style = &p->style;
        float t = p->age / p->life;
        float width = p->size * (1.0f + (style->grow - 1.0f) * t) * cam->zoom;
        if (width <= 0.0f) continue;

        Vec2 at = opx_camera_world_to_screen(cam, p->position);
        OPXSpriteDraw s = opx_sprite(r->whiteTexture, at.x, at.y);
        s.src  = (OPXRect){0, 0, 1, 1};
        s.size = vec2(width, width);
        if (style->art) {
            const OPXArt* art = style->art;
            int frame = (int)(t * (float)art->frameCount);
            s.texture = art->texture;
            s.src     = opx_sheet_frame(&art->sheet, frame < art->frameCount ? frame : art->frameCount - 1);
            s.size.y  = width * (float)art->frameH / (float)art->frameW;
        }

        s.rotation = p->rotation;
        if (style->streak > 0.0f) {
            Vec3 tail = vec3_sub(p->position, vec3_scale(p->velocity, style->streak));
            Vec2 way  = vec2_sub(at, opx_camera_world_to_screen(cam, tail));
            s.size.x  += vec2_len(way);
            s.origin   = vec2(1.0f, 0.5f);   // the head is where the particle is
            s.rotation = atan2f(way.y, way.x);
        }

        float reach = s.size.x + s.size.y;
        if (at.x + reach < 0 || at.y + reach < 0 || at.x - reach > cam->viewW || at.y - reach > cam->viewH) continue;

        for (int c = 0; c < 4; c++)
            s.color[c] = (uint8_t)((float)style->from[c] + ((float)style->to[c] - (float)style->from[c]) * t + 0.5f);
        s.layer  = style->overlay ? OPX_LAYER_OVERLAY : OPX_LAYER_OBJECTS;
        s.depth  = opx_camera_depth(cam, p->position);
        s.glow   = style->glow;
        s.shader = style->shader;
        opx_sprite_draw(r, &s);
    }
}
