/* GPL-3.0-only. Vertical Shorts motion, independent of rendering/networking. */
#ifndef VT_SHORTS_SWIPE_H
#define VT_SHORTS_SWIPE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int tracking, blocked, dragging, pointer;
    float start_x, start_y, last_x, last_y, offset, velocity;
    uint64_t last_us;
} VtShortsSwipe;
enum { VT_SHORTS_HEIGHT = 512, VT_SHORTS_PORTRAIT_WIDTH = 544, VT_SHORTS_PORTRAIT_HEIGHT = 960 };
void vt_shorts_swipe_reset(VtShortsSwipe *state);
/* Convert a front touchscreen point to the clockwise-held portrait viewport. */
void vt_shorts_portrait_point(float *x, float *y);
/* Each MOVE updates the pixel offset; a release returns next=1/previous=-1. */
int vt_shorts_swipe_update(VtShortsSwipe *state, int contacts, int pointer,
    int pressed, float x, float y, uint64_t now, int index, int count, int more, int portrait);
#ifdef __cplusplus
}
#endif
#endif
