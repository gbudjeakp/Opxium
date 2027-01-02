#include "save_picture.h"
#include "screenshot.h"
#include "../core/save_file.h"
#include "../core/platform.h"
#include "opxium/save.h"
#include <stdio.h>
#include <string.h>

#define PICTURE_WIDTH 320

static OPXScreenshot shot;   // only while a picture is being taken

static void key_of(const char* slot, char* key, size_t capacity) { snprintf(key, capacity, "save picture: %s", slot); }

void opx_save_take_picture(OpxiumEngine* engine, const char* slot) {
    if (opx_save_slot_ok(slot)) snprintf(engine->savePicture, sizeof(engine->savePicture), "%s", slot);
}

void opx_save_picture_record(OpxiumEngine* engine, VkCommandBuffer cmd) {
    if (opx_screenshot_create(&shot, engine->device, engine->physicalDevice, engine->swapchain.imageFormat, engine->swapchain.extent))
        opx_screenshot_record(&shot, cmd, engine->screen.picture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    else opx_screenshot_destroy(&shot, engine->device);
}

void opx_save_picture_finish(OpxiumEngine* engine) {
    if (!engine->savePicture[0]) return;
    char path[OPX_PATH_MAX], key[OPX_ASSET_KEY_MAX];
    if (shot.buffer) {
        vkDeviceWaitIdle(engine->device);
        opx_save_file_make_dir(&engine->project);
        if (!opx_save_file_path(&engine->project, engine->savePicture, ".png", path, sizeof(path)) ||
            !opx_screenshot_save_small(&shot, engine->device, path, PICTURE_WIDTH))
            fprintf(stderr, "[Opxium Save] Could not keep a picture for %s\n", engine->savePicture);
        uint32_t id;
        key_of(engine->savePicture, key, sizeof(key));
        if (opx_assetmap_find(&engine->textureCache, key, &id)) {
            if (id == OPX_INVALID_TEXTURE.id) opx_assetmap_add(&engine->textureCache, key, opx_texture_load(&engine->sprites, path).id);
            else opx_texture_reload(&engine->sprites, (OPXTextureHandle){id}, path);
        }
        opx_screenshot_destroy(&shot, engine->device);
    }
    engine->savePicture[0] = '\0';
}

OPXTextureHandle opx_save_picture(OpxiumEngine* engine, const char* slot) {
    char path[OPX_PATH_MAX], key[OPX_ASSET_KEY_MAX];
    if (!engine->spritesReady || !opx_save_slot_ok(slot)) return OPX_INVALID_TEXTURE;
    uint32_t id;
    key_of(slot, key, sizeof(key));
    if (!opx_save_file_path(&engine->project, slot, ".png", path, sizeof(path))) return OPX_INVALID_TEXTURE;
    const bool there = opx_platform_changed(path) != 0;   // the slot may have been deleted since
    if (opx_assetmap_find(&engine->textureCache, key, &id)) return there ? (OPXTextureHandle){id} : OPX_INVALID_TEXTURE;
    OPXTextureHandle t = OPX_INVALID_TEXTURE;
    if (there)
        t = opx_texture_load(&engine->sprites, path);
    opx_assetmap_add(&engine->textureCache, key, t.id);   // also when there is none, so the disk is asked once
    return t;
}
