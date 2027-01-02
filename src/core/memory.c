#include "opxium/memory.h"
#include "opxium/engine.h"
#include <stdio.h>
#include <string.h>

static void name_of(const OpxiumEngine* engine, uint32_t texture, char* out, size_t size) {
    snprintf(out, size, "made in code");
    for (int i = 0; i < engine->textureCache.count; i++)
        if (engine->textureCache.entries[i].value == texture && engine->textureCache.entries[i].key[0]) { snprintf(out, size, "%s", engine->textureCache.entries[i].key); return; }
    for (int i = 0; i < engine->artCount; i++)
        if (engine->arts[i] && engine->arts[i]->texture.id == texture) { snprintf(out, size, "%s", engine->arts[i]->name); return; }
}

OPXPictureMemory opx_picture_memory(const OpxiumEngine* engine) {
    OPXPictureMemory m = {0};
    uint32_t ids[8] = {0};
    const OPXSpriteRenderer* r = &engine->sprites;
    for (int i = 0; i < OPX_ATLAS_MAX_PAGES; i++) if (r->pages[i].used) m.pages += (size_t)r->pages[i].size * (size_t)r->pages[i].size * 4;
    m.bytes = m.pages;
    for (uint32_t i = 0; i < OPX_MAX_TEXTURES; i++) {
        const OPXTexture* t = &r->textures[i];
        if (!t->used) continue;
        m.pictures++;
        const size_t bytes = t->bytes ? t->bytes : (size_t)t->width * (size_t)t->height * 4;
        if (t->page == 0) m.bytes += bytes;
        int at = m.largestCount;
        while (at > 0 && m.largest[at - 1].bytes < bytes) at--;
        if (at == 8) continue;
        const int last = m.largestCount < 8 ? m.largestCount++ : 7;
        for (int k = last; k > at; k--) { m.largest[k] = m.largest[k - 1]; ids[k] = ids[k - 1]; }
        m.largest[at] = (OPXPictureSize){.bytes = bytes, .width = t->width, .height = t->height};
        ids[at] = i;
    }
    for (int i = 0; i < m.largestCount; i++) name_of(engine, ids[i], m.largest[i].name, sizeof(m.largest[i].name));
    return m;
}

void opx_memory_check(OpxiumEngine* engine) {
    if (engine->config.pictureMemory <= 0 || engine->memoryTold) return;
    const OPXPictureMemory m = opx_picture_memory(engine);
    if (m.bytes <= (size_t)engine->config.pictureMemory * 1024 * 1024) return;
    engine->memoryTold = true;
    fprintf(stderr, "[Opxium Memory] The pictures take %.1f MB, and pictureMemory in config/game.json is %d. The largest:\n",
            (double)m.bytes / 1048576.0, engine->config.pictureMemory);
    for (int i = 0; i < m.largestCount; i++)
        fprintf(stderr, "    %6.1f MB  %d x %d  %s\n", (double)m.largest[i].bytes / 1048576.0, m.largest[i].width, m.largest[i].height, m.largest[i].name);
}
