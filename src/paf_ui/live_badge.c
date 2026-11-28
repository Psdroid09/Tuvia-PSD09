#include "paf_ui/live_badge.h"
#include <string.h>
void vt_live_badge_reset(VtLiveBadge *state) { memset(state, 0, sizeof *state); }
void vt_live_badge_rejoin(VtLiveBadge *state) {
    float gray = state->gray;
    vt_live_badge_reset(state);
    state->gray = gray;
}
static void update(VtLiveBadge *s, uint64_t now, uint64_t position, int ready, double delay, unsigned char alpha[3]) {
    double elapsed = s->sampled_us && now >= s->sampled_us ? (now - s->sampled_us) / 1000.0 : 0;
    if (s->initialized && elapsed > 0 && position >= s->position_ms) {
        s->delay_ms += elapsed - (position - s->position_ms);
        if (s->delay_ms < 0) s->delay_ms = 0;
        if (s->delay_ms > 86400000) s->delay_ms = 86400000;
    } else if (ready) { s->initialized = 1; s->delay_ms = 0; }
    if (delay >= 0) s->delay_ms = delay;
    if (s->delay_ms > 6000) s->behind = 1;
    else if (s->delay_ms < 2000) s->behind = 0;
    float target = s->behind ? 1 : 0;
    float dt = elapsed > 50 ? 50 : (float)elapsed;
    s->gray += (target - s->gray) * dt / (120 + dt);
    s->sampled_us = now; s->position_ms = position;
    float phase = (now % 2000000) / 1000000.0f;
    if (phase > 1) phase = 2 - phase;
    phase = phase * phase * (3 - 2 * phase);
    alpha[0] = (unsigned char)((1 - phase) * (1 - s->gray) * 255 + 0.5f);
    alpha[1] = (unsigned char)(phase * (1 - s->gray) * 255 + 0.5f);
    alpha[2] = (unsigned char)(s->gray * 255 + 0.5f);
}
void vt_live_badge_update(VtLiveBadge *s, uint64_t now, uint64_t position, int ready, unsigned char alpha[3]) {
    update(s, now, position, ready, -1, alpha);
}
void vt_live_badge_update_window(VtLiveBadge *s, uint64_t now, uint64_t position, int ready,
    uint64_t delay_ms, unsigned char alpha[3]) {
    update(s, now, position, ready, (double)delay_ms, alpha);
}
