#include "scripts/features.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool features_init(Features* f, OpxiumEngine* engine) {
    if (!movement_init(&f->movement) || !worlds_init(&f->worlds) || !heights_init(&f->heights, engine) ||
        !sparks_init(&f->sparks) || !toolkit_init(&f->toolkit, engine) || !fight_init(&f->fight, engine) ||
        !night_init(&f->night, engine) || !storm_init(&f->storm, engine)) return false;
    widgets_page_reset(&f->widgets);
    story_page_init(&f->story, engine);
    crates_init(&f->crates, engine);
    interface_init(&f->interface, engine);

    // Carry on from last time, or start with the fallbacks if there is no save yet
    OPXSave* save = opx_save_load(&engine->project, "progress");
    f->visits = (int)opx_save_number(save, "visits", 0) + 1;
    int page  = (int)opx_save_number(save, "page", 0);
    f->page   = page >= 0 && page < PAGE_COUNT ? (Page)page : PAGE_MOVEMENT;
    snprintf(f->name.text, sizeof(f->name.text), "%s", opx_save_string(save, "name", "Player"));
    opx_save_free(save);
    features_save(f, engine);

    opxium_engine_set_clear_color(engine, 24, 28, 44);
    return true;
}

void features_shutdown(Features* f) {
    opx_tilemap_destroy(&f->movement.map);
    opx_tilemap_destroy(&f->heights.map);
    opx_tilemap_destroy(&f->toolkit.map);
    worlds_shutdown(&f->worlds);
    opx_particles_destroy(&f->sparks.particles);
    story_page_shutdown(&f->story);
    fight_shutdown(&f->fight);
    night_shutdown(&f->night);
    storm_shutdown(&f->storm);
}

void features_save(Features* f, OpxiumEngine* engine) {
    OPXSave* save = opx_save_new();
    opx_save_set_number(save, "visits", f->visits);
    opx_save_set_number(save, "page", f->page);
    opx_save_set_string(save, "name", f->name.text);
    bool ok = opx_save_write(&engine->project, "progress", save);
    snprintf(f->message, sizeof(f->message), "%s", ok ? "Saved" : "Could not save");
    opx_save_free(save);
}

static void update_menu(Features* f, OpxiumEngine* engine) {
    if (f->editingName && f->name.state != OPX_TEXT_EDITING) {
        f->editingName = false;
        if (f->name.state == OPX_TEXT_SUBMITTED) features_save(f, engine);
    }
    if (!f->rebinding[0]) return;
    OPXRebindState state = opx_input_rebind_state(&engine->input);
    if (state == OPX_REBIND_WAITING) return;
    if (state == OPX_REBIND_DONE) {
        opx_input_save_player_map(&engine->input, &engine->project);
        snprintf(f->message, sizeof(f->message), "Changed '%s'", f->rebinding);
    } else {
        snprintf(f->message, sizeof(f->message), "Cancelled");
    }
    f->rebinding[0] = '\0';
}

void features_update(OpxiumEngine* engine, float dt, void* userData) {
    Features* f = userData;
    const OPXInput* in = &engine->input;

    update_menu(f, engine);
    if (opx_action_pressed(in, "quit")) opxium_engine_request_quit(engine);
    if (opx_action_pressed(in, "menu")) f->menuOpen = !f->menuOpen;
    if (opx_action_pressed(in, "fullscreen")) opxium_engine_set_fullscreen(engine, !opxium_engine_is_fullscreen(engine));
    if (opx_action_pressed(in, "page")) {
        f->page = (Page)((f->page + 1) % PAGE_COUNT);
        opx_split_screen(engine, 1);   // what only some pages use
        opx_ambient(engine, 0xFFFFFF);
        opx_light_heights(engine, false);
        features_save(f, engine);
    }

    switch (f->page) {
        case PAGE_WORLDS:  worlds_update(&f->worlds, engine, !f->menuOpen); break;
        case PAGE_HEIGHTS: heights_update(&f->heights, engine); break;
        case PAGE_CRATES:
        case PAGE_MACHINES: crates_update(&f->crates, engine, f->page == PAGE_MACHINES, !f->menuOpen); break;
        case PAGE_SPARKS:  sparks_update(&f->sparks, engine, dt, !f->menuOpen); break;
        case PAGE_INTERFACE: opx_art_update(&f->interface.gem, dt); break;
        case PAGE_TOOLKIT: toolkit_update(&f->toolkit, engine); break;
        case PAGE_WIDGETS: widgets_page_update(&f->widgets, dt); break;
        case PAGE_STORY:   story_page_update(&f->story, engine); break;
        case PAGE_FIGHT:   fight_update(&f->fight, engine, dt); break;
        case PAGE_NIGHT:   night_update(&f->night, engine, dt); break;
        case PAGE_STORM:   storm_update(&f->storm, engine, dt); break;
        default:           movement_update(&f->movement, engine); break;
    }
}

void features_fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    Features* f = userData;
    switch (f->page) {
        case PAGE_WORLDS:  worlds_fixed_update(&f->worlds, dt); break;
        case PAGE_HEIGHTS: heights_fixed_update(&f->heights, engine, dt); break;
        case PAGE_CRATES:
        case PAGE_MACHINES: break;   // the engine steps its physics world by itself
        case PAGE_SPARKS:
        case PAGE_INTERFACE:
        case PAGE_WIDGETS:
        case PAGE_STORY:
        case PAGE_FIGHT:
        case PAGE_NIGHT:
        case PAGE_STORM: break;
        case PAGE_TOOLKIT:
            engine->cameraShake.strength = f->widgets.shake ? 12.0f : 0.0f;   // the switch on the next page
            toolkit_fixed_update(&f->toolkit, engine, dt);
            break;
        default:           movement_fixed_update(&f->movement, engine, dt); break;
    }
}

void features_draw(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    Features* f = userData;
    switch (f->page) {
        case PAGE_WORLDS:  worlds_draw(&f->worlds, engine); break;
        case PAGE_HEIGHTS: heights_draw(&f->heights, engine); break;
        case PAGE_CRATES:
        case PAGE_MACHINES: crates_draw(&f->crates, engine); break;
        case PAGE_SPARKS:  sparks_draw(&f->sparks, engine); break;
        case PAGE_INTERFACE:
        case PAGE_WIDGETS:
        case PAGE_STORY: break;
        case PAGE_TOOLKIT: toolkit_draw(&f->toolkit, engine); break;
        case PAGE_FIGHT:   fight_draw(&f->fight, engine); break;
        case PAGE_NIGHT:   night_draw(&f->night, engine); break;
        case PAGE_STORM:   storm_draw(&f->storm, engine); break;
        default:           movement_draw(&f->movement, engine); break;
    }
}

void draw_world_rect(OpxiumEngine* engine, float x, float y, float w, float h, const uint8_t color[3], int layer) {
    // Round both edges so neighbours meet without gaps
    Vec2 a = opx_camera_world_to_screen(&engine->camera, vec3(x, y, 0));
    Vec2 b = opx_camera_world_to_screen(&engine->camera, vec3(x + w, y + h, 0));
    float x0 = roundf(a.x), y0 = roundf(a.y);
    opx_sprites_rect(&engine->sprites, x0, y0, roundf(b.x) - x0, roundf(b.y) - y0, color[0], color[1], color[2], 255, layer, 0);
}

void draw_world_line(OpxiumEngine* engine, Vec2 from, Vec2 to, const uint8_t color[3]) {
    Vec2 a = opx_camera_world_to_screen(&engine->camera, vec3(from.x, from.y, 0));
    Vec2 b = opx_camera_world_to_screen(&engine->camera, vec3(to.x, to.y, 0));
    Vec2 d = vec2_sub(b, a);
    int dots = (int)(vec2_len(d) / 3.0f) + 1;
    for (int i = 0; i <= dots; i++) {
        Vec2 p = vec2_add(a, vec2_scale(d, (float)i / (float)dots));
        opx_sprites_rect(&engine->sprites, roundf(p.x) - 1, roundf(p.y) - 1, 3, 3, color[0], color[1], color[2], 255, OPX_LAYER_OVERLAY, 0);
    }
}
