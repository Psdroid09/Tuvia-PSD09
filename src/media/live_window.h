/* GPL-3.0-only. A live slider uses the remote DVR index with a fixed broadcast origin. */
#ifndef VT_LIVE_WINDOW_H
#define VT_LIVE_WINDOW_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint64_t start_ms, edge_ms, session_start_ms, generation;
} VtLiveWindow;
typedef struct {
    uint64_t generation, decoder_origin_ms;
    int initialized;
} VtLiveClock;
void vt_live_clock_reset(VtLiveClock *clock);
uint64_t vt_live_clock_position(VtLiveClock *clock, const VtLiveWindow *window,
                                uint64_t decoder_ms, int ready);
uint64_t vt_live_window_target(const VtLiveWindow *window, float fraction);
float vt_live_window_fraction(const VtLiveWindow *window, uint64_t position_ms);
#ifdef __cplusplus
}
#endif
#endif
