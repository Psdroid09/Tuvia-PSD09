/* GPL-3.0-only. Motion of the Shorts comment sheet: it slides up to open,
 * slides down to close, and can be dragged down to dismiss. */
#ifndef VT_COMMENT_SHEET_H
#define VT_COMMENT_SHEET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float progress;          /* 0 = closed (below the screen), 1 = open */
    float from, to;
    uint64_t start_us, duration_us;
    int animating;
    int dragging;
    float drag_start_y, drag_start_progress, last_y, velocity; /* px/ms, + = down */
    uint64_t last_us;
} VtCommentSheet;

enum {
    VT_SHEET_FULL_US = 260000,  /* a full open or close */
    VT_SHEET_MIN_US = 90000
};

void vt_sheet_reset(VtCommentSheet *sheet);
/* Eases from the current position to `to` (0 or 1). */
void vt_sheet_animate(VtCommentSheet *sheet, float to, uint64_t now_us);
/* Advances an animation and returns the current progress. */
float vt_sheet_update(VtCommentSheet *sheet, uint64_t now_us);
void vt_sheet_drag_begin(VtCommentSheet *sheet, float y, uint64_t now_us);
/* `travel` is the sheet's height: dragging that far down closes it fully. */
void vt_sheet_drag_move(VtCommentSheet *sheet, float y, float travel, uint64_t now_us);
/* Ends a drag and starts settling. Returns 1 when the sheet will close. */
int vt_sheet_drag_end(VtCommentSheet *sheet, uint64_t now_us);
/* Fully closed and at rest. */
int vt_sheet_closed(const VtCommentSheet *sheet);

#ifdef __cplusplus
}
#endif

#endif
