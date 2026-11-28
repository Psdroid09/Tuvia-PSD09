/* GPL-3.0-only. Pull-to-refresh only starts from a viewport's upper edge. */
#ifndef VT_PULL_REFRESH_H
#define VT_PULL_REFRESH_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int tracking, blocked, pointer, armed;
    float start_x, start_y, last_x, last_y, distance;
    float offset, settle_from, settle_to;
    uint64_t settle_started;
    int settling, refreshing;
} VtPullRefresh;
enum { VT_PULL_REFRESH_DISTANCE = 128, VT_PULL_REFRESH_HOLD = 64 };
void vt_pull_refresh_reset(VtPullRefresh *state);
/* Returns one on release after a downward pull. Scrolling upward, dragging
 * sideways, multitouch, and pulls that began mid-list never refresh. */
int vt_pull_refresh_touch(VtPullRefresh *state, int contacts, int pointer, int pressed, int released,
    float x, float y, int can_start, uint64_t now_us);
float vt_pull_refresh_update(VtPullRefresh *state, uint64_t now_us);
void vt_pull_refresh_finish(VtPullRefresh *state, uint64_t now_us);
void vt_pull_refresh_cancel(VtPullRefresh *state, uint64_t now_us);
int vt_pull_refresh_owns(const VtPullRefresh *state);
#ifdef __cplusplus
}
#endif
#endif
