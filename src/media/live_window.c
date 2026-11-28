#include "media/live_window.h"
#include <string.h>
void vt_live_clock_reset(VtLiveClock *clock) { memset(clock, 0, sizeof *clock); }
uint64_t vt_live_clock_position(VtLiveClock *clock, const VtLiveWindow *window,
                                uint64_t decoder_ms, int ready) {
    if (!clock->initialized || clock->generation != window->generation) {
        if (ready) {
            clock->initialized = 1;
            clock->generation = window->generation;
            clock->decoder_origin_ms = decoder_ms;
        }
        return window->session_start_ms;
    }
    const uint64_t elapsed = decoder_ms >= clock->decoder_origin_ms ? decoder_ms - clock->decoder_origin_ms : 0;
    return window->session_start_ms + elapsed;
}
uint64_t vt_live_window_target(const VtLiveWindow *window, float fraction) {
    if (!(fraction > 0)) fraction = 0;
    if (fraction > 1) fraction = 1;
    if (window->edge_ms <= window->start_ms) return window->start_ms;
    return window->start_ms + (uint64_t)((window->edge_ms - window->start_ms) * (double)fraction);
}
float vt_live_window_fraction(const VtLiveWindow *window, uint64_t position_ms) {
    if (window->edge_ms <= window->start_ms || position_ms >= window->edge_ms) return 1;
    if (position_ms <= window->start_ms) return 0;
    return (float)((double)(position_ms - window->start_ms) / (window->edge_ms - window->start_ms));
}
