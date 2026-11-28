/* GPL-3.0-only. Two-page Watch panel; screen coordinates and normalized travel. */
#ifndef VT_PAF_WATCH_PAGER_H
#define VT_PAF_WATCH_PAGER_H
#include "paf_ui/home_swipe.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    VtHomeSwipe swipe;
    VtHomeSettle motion;
    float position;
    int page, target;
    uint64_t click_until;
} VtWatchPager;
void vt_watch_pager_reset(VtWatchPager *p, int page);
void vt_watch_pager_select(VtWatchPager *p, int page, uint64_t now);
/* Returns true while a horizontal gesture owns the panel. */
int vt_watch_pager_touch(VtWatchPager *p, int contacts, int pointer, int pressed,
    float x, float y, uint64_t now);
float vt_watch_pager_tick(VtWatchPager *p, uint64_t now);
int vt_watch_pager_busy(const VtWatchPager *p);
#ifdef __cplusplus
}
#endif
#endif
