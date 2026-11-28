#include "paf_ui/pull_refresh.h"
#include <string.h>
static float absolute(float value) { return value < 0 ? -value : value; }
void vt_pull_refresh_reset(VtPullRefresh *state) { memset(state, 0, sizeof *state); }
float vt_pull_refresh_update(VtPullRefresh *s, uint64_t now) {
    if (s->settling) {
        float t = now > s->settle_started ? (now - s->settle_started) / 220000.0f : 0;
        if (t >= 1) { t = 1; s->settling = 0; }
        float remaining = 1 - t;
        float eased = 1 - remaining * remaining * remaining;
        s->offset = s->settle_from + (s->settle_to - s->settle_from) * eased;
    }
    return s->offset;
}
static void settle(VtPullRefresh *s, float target, uint64_t now) {
    vt_pull_refresh_update(s, now);
    s->settle_from = s->offset; s->settle_to = target; s->settle_started = now;
    s->settling = s->offset != target;
}
void vt_pull_refresh_cancel(VtPullRefresh *s, uint64_t now) {
    s->tracking = s->armed = s->refreshing = 0;
    s->distance = 0;
    if (!s->settling || s->settle_to != 0) settle(s, 0, now);
}
void vt_pull_refresh_finish(VtPullRefresh *s, uint64_t now) { vt_pull_refresh_cancel(s, now); }
int vt_pull_refresh_owns(const VtPullRefresh *s) {
    return (s->tracking && !s->blocked && s->distance > 12) || s->refreshing || s->settling;
}
int vt_pull_refresh_touch(VtPullRefresh *s, int contacts, int pointer, int pressed, int released,
    float x, float y, int can_start, uint64_t now) {
    vt_pull_refresh_update(s, now);
    if (s->refreshing || s->settling) return 0;
    if (!contacts) {
        // Missing samples are not release events. They can retract the
        // indicator but must never start a network request under the finger.
        const float dx = absolute(x - s->start_x), dy = y - s->start_y;
        const int refresh = released && s->tracking && !s->blocked && s->armed &&
            dy >= VT_PULL_REFRESH_DISTANCE && dy > dx * 1.5f;
        s->tracking = s->armed = s->blocked = 0;
        s->distance = 0;
        s->refreshing = refresh;
        settle(s, refresh ? VT_PULL_REFRESH_HOLD : 0, now);
        return refresh;
    }
    if (contacts != 1 || (s->tracking && pointer != s->pointer)) {
        s->blocked = 1; s->armed = 0;
        settle(s, 0, now);
        return 0;
    }
    if (s->blocked) return 0;
    if (!s->tracking) {
        if (!pressed || !can_start) return 0;
        s->tracking = 1; s->pointer = pointer;
        s->start_x = x; s->start_y = y;
    }
    float dx = absolute(x - s->start_x), dy = y - s->start_y;
    if ((dx > 12 && dx > absolute(dy)) || dy < -12) {
        s->blocked = 1; s->armed = 0;
        settle(s, 0, now);
        return 0;
    }
    s->last_x = x; s->last_y = y;
    s->distance = dy > 0 ? dy : 0;
    s->armed = dy >= VT_PULL_REFRESH_DISTANCE && dy > dx * 1.5f;
    float visible = dy > 12 ? (dy - 12) * VT_PULL_REFRESH_HOLD / (VT_PULL_REFRESH_DISTANCE - 12) : 0;
    // Extra distance stretches against resistance rather than continuing
    // linearly through the page. The trigger is measured in finger pixels.
    if (visible > VT_PULL_REFRESH_HOLD) {
        float extra = visible - VT_PULL_REFRESH_HOLD;
        visible = VT_PULL_REFRESH_HOLD + extra / (1 + extra / 24);
    }
    s->offset = visible;
    return 0;
}
