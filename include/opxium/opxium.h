#ifndef OPXIUM_H
#define OPXIUM_H

// Main include file for Opxium Engine
// Include this single header to access all engine functionality

#include "types.h"
#include "window.h"
#include "instance.h"
#include "device.h"
#include "surface.h"
#include "swapchain.h"
#include "engine.h"
#include "tilemap.h"
#include "terrain.h"
#include "mapgen.h"
#include "pathfinding.h"
#include "raycast.h"
#include "sprite.h"
#include "camera.h"
#include "sprite_renderer.h"
#include "tilemap_draw.h"
#include "body25.h"
#include "save.h"
#include "platformer.h"
#include "shape2d.h"
#include "art.h"
#include "particles.h"
#include "level.h"
#include "mapfile.h"
#include "movers.h"
#include "random.h"
#include "tween.h"
#include "widgets.h"
#include "shortcuts.h"
#include "stats.h"
#include "story.h"
#include "events.h"
#include "spatial.h"
#include "translate.h"
#include "run.h"
#include "strokes.h"
#include "brain.h"
#include "flow.h"
#include "items.h"
#include "clock.h"
#include "attack.h"
#include "screen.h"
#include "loading.h"
#include "popup.h"
#include "debug.h"
#include "quest.h"
#include "turns.h"
#include "cutscene.h"
#include "achieve.h"
#include "jobs.h"
#include "net.h"
#include "richtext.h"
#include "access.h"
#include "replay.h"
#include "beat.h"
#include "weather.h"
#include "mods.h"
#include "chunks.h"
#include "cloud.h"
#include "lobby.h"
#include "memory.h"
#include "console.h"
#include "editor.h"
#include "bag_ui.h"
#include "touch.h"

// Version info
#define OPXIUM_VERSION_MAJOR 0
#define OPXIUM_VERSION_MINOR 8
#define OPXIUM_VERSION_PATCH 0

#define OPXIUM_MAKE_VERSION(major, minor, patch) \
    (((major) << 22) | ((minor) << 12) | (patch))

#define OPXIUM_VERSION OPXIUM_MAKE_VERSION(OPXIUM_VERSION_MAJOR, OPXIUM_VERSION_MINOR, OPXIUM_VERSION_PATCH)

#endif // OPXIUM_H
