/* GPL-3.0-only. Broadcast badge animation and accumulated playback delay. */
#ifndef VT_LIVE_BADGE_H
#define VT_LIVE_BADGE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint64_t sampled_us, position_ms;
    double delay_ms;
    float gray;
    int initialized, behind;
} VtLiveBadge;
void vt_live_badge_reset(VtLiveBadge *state);
/* A successful reopen resets delay while retaining the current fade color. */
void vt_live_badge_rejoin(VtLiveBadge *state);
/* Startup buffering has no clock origin. Once frames play, pauses/stalls
 * accumulate delay against the advancing broadcast. A new edge seek resets
 * the origin after reopening the latest HLS window, never by relabeling it. */
void vt_live_badge_update(VtLiveBadge *state, uint64_t now_us, uint64_t position_ms,
    int ready, unsigned char alpha[3]);
void vt_live_badge_update_window(VtLiveBadge *state, uint64_t now_us, uint64_t position_ms,
    int ready, uint64_t delay_ms, unsigned char alpha[3]);
#ifdef __cplusplus
}
#endif
#endif
