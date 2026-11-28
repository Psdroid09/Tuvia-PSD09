/* GPL-3.0-only. */
#include "paf_ui/comment_sheet.h"
#include <string.h>

/* A drag released this fast downwards closes the sheet even near the top. */
#define FLICK_PX_PER_MS 0.5f
/* Otherwise it closes once dragged below this much of its height. */
#define CLOSE_BELOW 0.7f

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void vt_sheet_reset(VtCommentSheet *sheet) { memset(sheet, 0, sizeof *sheet); }

void vt_sheet_animate(VtCommentSheet *sheet, float to, uint64_t now_us) {
    sheet->dragging = 0;
    sheet->from = sheet->progress;
    sheet->to = clamp01(to);
    float distance = sheet->to - sheet->from;
    if (distance < 0) distance = -distance;
    if (distance <= 0) { sheet->animating = 0; return; }
    uint64_t duration = (uint64_t)(VT_SHEET_FULL_US * distance);
    sheet->duration_us = duration < VT_SHEET_MIN_US ? VT_SHEET_MIN_US : duration;
    sheet->start_us = now_us;
    sheet->animating = 1;
}

float vt_sheet_update(VtCommentSheet *sheet, uint64_t now_us) {
    if (!sheet->animating) return sheet->progress;
    float t = now_us <= sheet->start_us ? 0 : (float)(now_us - sheet->start_us) / (float)sheet->duration_us;
    if (t >= 1) {
        sheet->progress = sheet->to;
        sheet->animating = 0;
        return sheet->progress;
    }
    const float inverse = 1 - t;
    const float eased = 1 - inverse * inverse * inverse; /* ease-out cubic */
    sheet->progress = sheet->from + (sheet->to - sheet->from) * eased;
    return sheet->progress;
}

void vt_sheet_drag_begin(VtCommentSheet *sheet, float y, uint64_t now_us) {
    sheet->animating = 0;
    sheet->dragging = 1;
    sheet->drag_start_y = sheet->last_y = y;
    sheet->drag_start_progress = sheet->progress;
    sheet->velocity = 0;
    sheet->last_us = now_us;
}

void vt_sheet_drag_move(VtCommentSheet *sheet, float y, float travel, uint64_t now_us) {
    if (!sheet->dragging || travel <= 0) return;
    if (now_us > sheet->last_us) {
        const float speed = (y - sheet->last_y) / ((float)(now_us - sheet->last_us) / 1000.0f);
        sheet->velocity = sheet->velocity * 0.4f + speed * 0.6f;
    }
    sheet->last_y = y;
    sheet->last_us = now_us;
    sheet->progress = clamp01(sheet->drag_start_progress - (y - sheet->drag_start_y) / travel);
}

int vt_sheet_drag_end(VtCommentSheet *sheet, uint64_t now_us) {
    if (!sheet->dragging) return 0;
    const int flick_down = sheet->velocity >= FLICK_PX_PER_MS;
    const int flick_up = sheet->velocity <= -FLICK_PX_PER_MS;
    const int close = flick_down || (!flick_up && sheet->progress < CLOSE_BELOW);
    vt_sheet_animate(sheet, close ? 0.0f : 1.0f, now_us);
    return close;
}

int vt_sheet_closed(const VtCommentSheet *sheet) {
    return sheet->progress <= 0 && !sheet->animating && !sheet->dragging;
}
