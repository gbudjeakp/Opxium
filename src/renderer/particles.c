#include "opxium/particles.h"
#include "opxium/engine.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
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
    free(ps->ends);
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

bool opx_particles_throw(OPXParticles* ps, const OPXParticleStyle* style, Vec3 at, Vec3 velocity) {
    if (!opx_particles_burst(ps, style, at, 1)) return false;
    ps->items[ps->count - 1].velocity = velocity;
    return true;
}

void opx_particles_pull(OPXParticles* ps, Vec3 at, float strength, float reach) {
    if (ps->pullCount == OPX_PARTICLE_PULLS || reach <= 0.0f) return;
    ps->pulls[ps->pullCount].at       = at;
    ps->pulls[ps->pullCount].strength = strength;
    ps->pulls[ps->pullCount++].reach  = reach;
}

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

static bool wall_at(const OPXParticles* ps, float x, float y, float z) {
    const int tx = (int)floorf(x / ps->map->tileSize), ty = (int)floorf(y / ps->map->tileSize);
    if (tx < 0 || ty < 0 || tx >= ps->map->width || ty >= ps->map->height) return false;
    const OPXTile* t = &ps->map->tiles[ty * ps->map->width + tx];
    return (t->flags & OPX_TILE_BLOCKED) != 0 || (float)t->height > z + 0.01f;
}

// False when that was its end
static bool move(const OPXParticles* ps, OPXParticle* p, float dt) {
    const OPXParticleStyle* s = &p->style;
    float slow = s->drag > 0.0f ? expf(-s->drag * dt) : 1.0f;
    float before = p->position.z;
    const Vec3 was = p->position;
    for (int i = 0; s->pulled != 0.0f && i < ps->pullCount; i++) {
        const Vec3 to = vec3_sub(ps->pulls[i].at, p->position);
        const float far_ = vec3_len(to), reach = ps->pulls[i].reach;
        if (far_ < 1e-3f || far_ >= reach) continue;
        p->velocity = vec3_add(p->velocity, vec3_scale(to, ps->pulls[i].strength * s->pulled * (1.0f - far_ / reach) * dt / far_));
    }
    p->velocity.x = (p->velocity.x + s->push.x * dt) * slow;
    p->velocity.y = (p->velocity.y + s->push.y * dt) * slow;
    p->velocity.z = (p->velocity.z - s->gravity * dt) * slow;
    p->position   = vec3_add(p->position, vec3_scale(p->velocity, dt));
    p->rotation  += p->spin * dt;

    if (s->hits && ps->map && !wall_at(ps, was.x, was.y, was.z)) {   // one that starts in a wall gets out
        const bool x = wall_at(ps, p->position.x, was.y, before), y = wall_at(ps, was.x, p->position.y, before);
        const bool corner = !x && !y && wall_at(ps, p->position.x, p->position.y, before);
        if (x || y || corner) {
            if (x || corner) { p->position.x = was.x; p->velocity.x *= -s->bounce; }
            if (y || corner) { p->position.y = was.y; p->velocity.y *= -s->bounce; }
            p->spin *= s->bounce;
            if (s->dies) return false;
        }
    }
    if (!s->lands || p->velocity.z > 0.0f) return true;
    // Only what came from above lands; what flew into the side of a cliff is behind it
    float ground = ground_at(ps, p->position.x, p->position.y);
    if (p->position.z > ground || before < ground) return true;
    p->position.z = ground;
    p->velocity   = vec3(p->velocity.x * s->bounce, p->velocity.y * s->bounce, -p->velocity.z * s->bounce);
    p->spin      *= s->bounce;
    return !s->dies;
}

// What it throws waits until the others have moved
static void remember_end(OPXParticles* ps, const OPXParticle* p) {
    if (ps->endCount == ps->endCapacity) {
        const int bigger = ps->endCapacity ? ps->endCapacity * 2 : 64;
        void* grown = realloc(ps->ends, sizeof(ps->ends[0]) * (size_t)bigger);
        if (!grown) return;
        ps->ends = grown;
        ps->endCapacity = bigger;
    }
    ps->ends[ps->endCount].then    = p->style.then;
    ps->ends[ps->endCount].count   = p->style.thenCount > 0 ? p->style.thenCount : 1;
    ps->ends[ps->endCount++].at    = p->position;
}

void opx_particles_update(OPXParticles* ps, float dt) {
    if (dt <= 0.0f) return;
    // Close the gaps without changing the order, or see-through ones would flicker
    int kept = 0;
    ps->endCount = 0;
    for (int i = 0; i < ps->count; i++) {
        OPXParticle* p = &ps->items[i];
        p->age += dt;
        if (p->age >= p->life || !move(ps, p, dt)) {
            if (p->style.then) remember_end(ps, p);
            continue;
        }
        if (kept != i) ps->items[kept] = *p;
        kept++;
    }
    ps->count = kept;
    ps->pullCount = 0;
    for (int i = 0; i < ps->endCount; i++) opx_particles_burst(ps, ps->ends[i].then, ps->ends[i].at, ps->ends[i].count);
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
        if (t < style->fadeIn) s.color[3] = (uint8_t)((float)s.color[3] * t / style->fadeIn);
        s.layer  = style->overlay ? OPX_LAYER_OVERLAY : OPX_LAYER_OBJECTS;
        s.depth  = opx_camera_depth(cam, p->position);
        s.glow   = style->glow;
        s.shader = style->shader;
        opx_sprite_draw(r, &s);
    }
}

// ── Styles in files ───────────────────────────────────────────────────────────

static float number(const cJSON* j, float scale) { return cJSON_IsNumber(j) ? (float)j->valuedouble * scale : 0.0f; }

static OPXRange range(const cJSON* j, float scale) {
    if (!cJSON_IsArray(j)) return (OPXRange){number(j, scale), number(j, scale)};
    return (OPXRange){number(cJSON_GetArrayItem(j, 0), scale), number(cJSON_GetArrayItem(j, 1), scale)};
}

static bool color(const cJSON* j, uint8_t out[4]) {
    if (!cJSON_IsString(j) || j->valuestring[0] != '#') return false;
    const size_t digits = strlen(j->valuestring + 1);
    char* end;
    unsigned long v = strtoul(j->valuestring + 1, &end, 16);
    if (*end || (digits != 6 && digits != 8)) return false;
    if (digits == 6) v = v << 8 | 0xFF;
    for (int i = 0; i < 4; i++) out[i] = (uint8_t)(v >> (24 - i * 8));
    return true;
}

bool opx_particle_style_parse(OPXParticleStyle* out, const char* json, OpxiumEngine* engine) {
    cJSON* root = json ? cJSON_Parse(json) : NULL;
    OPXParticleStyle s;
    memset(&s, 0, sizeof(s));
    if (!cJSON_IsObject(root)) { cJSON_Delete(root); return false; }
    const float degrees = OPX_PI / 180.0f;
    const struct { const char* name; OPXRange* to; float scale; } RANGES[] = {
        {"life", &s.life, 1}, {"speed", &s.speed, 1}, {"rise", &s.rise, 1}, {"size", &s.size, 1}, {"turn", &s.turn, degrees}, {"spin", &s.spin, degrees}};
    const struct { const char* name; float* to; float scale; } NUMBERS[] = {
        {"angle", &s.angle, degrees}, {"spread", &s.spread, degrees}, {"gravity", &s.gravity, 1}, {"drag", &s.drag, 1}, {"bounce", &s.bounce, 1},
        {"pulled", &s.pulled, 1}, {"grow", &s.grow, 1}, {"fadeIn", &s.fadeIn, 1}, {"streak", &s.streak, 1}};
    const struct { const char* name; bool* to; } SWITCHES[] = {
        {"lands", &s.lands}, {"hits", &s.hits}, {"dies", &s.dies}, {"glow", &s.glow}, {"overlay", &s.overlay}};
    for (const cJSON* j = root->child; j; j = j->next) {
        const char* name = j->string;
        bool known = false, right = true;
        for (size_t i = 0; i < sizeof(RANGES) / sizeof(RANGES[0]); i++)
            if (strcmp(name, RANGES[i].name) == 0) { known = true; right = cJSON_IsNumber(j) || cJSON_GetArraySize(j) == 2; *RANGES[i].to = range(j, RANGES[i].scale); }
        for (size_t i = 0; i < sizeof(NUMBERS) / sizeof(NUMBERS[0]); i++)
            if (strcmp(name, NUMBERS[i].name) == 0) { known = true; right = cJSON_IsNumber(j); *NUMBERS[i].to = number(j, NUMBERS[i].scale); }
        for (size_t i = 0; i < sizeof(SWITCHES) / sizeof(SWITCHES[0]); i++)
            if (strcmp(name, SWITCHES[i].name) == 0) { known = true; right = cJSON_IsBool(j); *SWITCHES[i].to = cJSON_IsTrue(j); }
        if (known) {}
        else if (strcmp(name, "from") == 0) { known = true; right = color(j, s.from); }
        else if (strcmp(name, "to") == 0) { known = true; right = color(j, s.to); }
        else if (strcmp(name, "push") == 0) { known = true; right = cJSON_GetArraySize(j) == 2; s.push = vec2(range(j, 1).min, range(j, 1).max); }
        else if (strcmp(name, "area") == 0) {
            known = true;
            right = cJSON_GetArraySize(j) == 2 || cJSON_GetArraySize(j) == 3;
            s.area = vec3(range(j, 1).min, range(j, 1).max, number(cJSON_GetArrayItem(j, 2), 1));
        }
        else if (strcmp(name, "thenCount") == 0) { known = true; right = cJSON_IsNumber(j); s.thenCount = (int)number(j, 1); }
        else if (strcmp(name, "then") == 0) { known = true; right = cJSON_IsString(j); if (right && engine) s.then = opx_assets_particles(engine, j->valuestring); }
        else if (strcmp(name, "art") == 0) { known = true; right = cJSON_IsString(j); if (right && engine) s.art = opx_assets_art(engine, j->valuestring); }
        else if (strcmp(name, "shader") == 0) { known = true; right = cJSON_IsString(j); if (right && engine) s.shader = opx_assets_shader(engine, j->valuestring); }
        if (!known) fprintf(stderr, "[Opxium Particles] There is nothing called \"%s\" in a style\n", name);
        else if (!right) fprintf(stderr, "[Opxium Particles] \"%s\" cannot be read: see \"Styles in files\" in particles.h\n", name);
    }
    cJSON_Delete(root);
    *out = s;
    return true;
}
