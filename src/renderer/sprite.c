#include "opxium/sprite.h"
#include <math.h>

OPXSpriteSheet opx_sheet_make(int textureW, int textureH, int cellW, int cellH, int spacing) {
    return opx_sheet_make_margin(textureW, textureH, cellW, cellH, spacing, 0);
}

OPXSpriteSheet opx_sheet_make_margin(int textureW, int textureH, int cellW, int cellH, int spacing, int margin) {
    OPXSpriteSheet sheet = {0};
    if (cellW <= 0 || cellH <= 0 || spacing < 0 || margin < 0) return sheet;
    sheet.cellW    = cellW;
    sheet.cellH    = cellH;
    sheet.spacing  = spacing;
    sheet.margin   = margin;
    sheet.columns  = (textureW - 2 * margin + spacing) / (cellW + spacing);
    sheet.rows     = (textureH - 2 * margin + spacing) / (cellH + spacing);
    if (sheet.columns < 0) sheet.columns = 0;
    if (sheet.rows < 0) sheet.rows = 0;
    return sheet;
}

int opx_sheet_frame_count(const OPXSpriteSheet* sheet) {
    return sheet->columns * sheet->rows;
}

OPXRect opx_sheet_frame(const OPXSpriteSheet* sheet, int index) {
    OPXRect r = {0, 0, 0, 0};
    if (index < 0 || index >= opx_sheet_frame_count(sheet)) return r;
    int col = index % sheet->columns;
    int row = index / sheet->columns;
    r.x = (float)(sheet->margin + col * (sheet->cellW + sheet->spacing));
    r.y = (float)(sheet->margin + row * (sheet->cellH + sheet->spacing));
    r.w = (float)sheet->cellW;
    r.h = (float)sheet->cellH;
    return r;
}

OPXAnimClip opx_anim_clip(int first, int count, float fps, bool loop) {
    OPXAnimClip clip = {first, count > 0 ? count : 1, fps, loop};
    return clip;
}

void opx_anim_play(OPXAnimator* anim, OPXAnimClip clip) {
    if (anim->clip.count > 0 && anim->clip.first == clip.first && anim->clip.count == clip.count &&
        anim->clip.fps == clip.fps && anim->clip.loop == clip.loop)
        return;
    anim->clip     = clip;
    anim->time     = 0.0f;
    anim->finished = false;
}

void opx_anim_update(OPXAnimator* anim, float dt) {
    if (anim->clip.count <= 0 || anim->finished || dt <= 0.0f) return;
    anim->time += dt;

    float length = (float)anim->clip.count / (anim->clip.fps > 0.0f ? anim->clip.fps : 1.0f);
    if (anim->clip.loop) {
        anim->time = fmodf(anim->time, length);
    } else if (anim->time >= length) {
        anim->time = length;
        anim->finished = true;
    }
}

int opx_anim_frame(const OPXAnimator* anim) {
    if (anim->clip.count <= 0) return 0;
    int offset = (int)(anim->time * anim->clip.fps);
    if (offset >= anim->clip.count) offset = anim->clip.count - 1;
    return anim->clip.first + offset;
}
