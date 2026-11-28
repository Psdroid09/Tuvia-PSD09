/* GPL-3.0-only. Touch-driven category paging, in screen pixels. */
#ifndef VT_PAF_HOME_SWIPE_H
#define VT_PAF_HOME_SWIPE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int tracking, blocked, dragging, pointer, category;
    float start_x, start_y, last_x, last_y, offset, velocity;
    uint64_t last_us;
} VtHomeSwipe;
typedef struct {
    float from, to, offset;
    uint64_t started_us;
    int duration_us, active, smooth;
} VtHomeSettle;
/* Two recycled native panes travel across every intervening category. */
typedef struct {
    int from, target, origin_pane, active;
} VtHomeFlight;
typedef struct {
    int category[2];
    float x[2];
} VtHomeFlightFrame;
void vt_home_swipe_reset(VtHomeSwipe *state);
/* Release returns a category step: left=next, right=previous.
 * While dragging, offset follows the finger 1:1, clamped at All/Live. */
int vt_home_swipe_update(VtHomeSwipe *state, int contacts, int pointer,
    int pressed, float x, float y, uint64_t now_us, int category, float width);
void vt_home_settle_begin(VtHomeSettle *state, float from, float to, uint64_t now_us);
float vt_home_settle_update(VtHomeSettle *state, uint64_t now_us);
int vt_home_flight_begin(VtHomeFlight *flight, VtHomeSettle *settle,
    int from, int target, int origin_pane, float width, uint64_t now_us);
void vt_home_flight_frame(const VtHomeFlight *flight, float offset, float width,
    VtHomeFlightFrame *frame);
int vt_home_flight_destination(const VtHomeFlight *flight);
#ifdef __cplusplus
}
#endif
#endif
