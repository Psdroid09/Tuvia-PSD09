/* GPL-3.0-only. Finger tracking and deterministic nonlinear settling. */
#include "paf_ui/home_swipe.h"
#include <string.h>
static float absf(float v) { return v < 0 ? -v : v; }
void vt_home_swipe_reset(VtHomeSwipe *s) { memset(s, 0, sizeof *s); }
static void movement(VtHomeSwipe *s, float x, float y, uint64_t now, float width) {
    float dx = x - s->start_x, dy = y - s->start_y;
    if (!s->dragging) {
        if (absf(dy) > 12 && absf(dy) > absf(dx)) { s->blocked = 1; return; }
        if (absf(dx) < 12 || absf(dx) < absf(dy) * 1.35f) {
            s->last_x=x; s->last_y=y; s->last_us=now; return;
        }
        s->dragging = 1;
    }
    float dt = (now - s->last_us) / 1000000.0f;
    if (dt > 0.001f) {
        float speed = (x - s->last_x) / dt;
        if (speed > 6000) speed = 6000;
        if (speed < -6000) speed = -6000;
        s->velocity = s->velocity * 0.45f + speed * 0.55f;
    }
    s->last_x = x; s->last_y = y; s->last_us = now;
    if (dx > width) dx = width;
    if (dx < -width) dx = -width;
    if ((s->category == 0 && dx > 0) || (s->category == 4 && dx < 0)) dx = 0;
    s->offset = dx;
}
int vt_home_swipe_update(VtHomeSwipe *s, int contacts, int pointer,
    int pressed, float x, float y, uint64_t now, int category, float width) {
    if (contacts == 0) {
        int step = 0;
        if (s->tracking && !s->blocked) {
            movement(s, x, y, now, width);
            float distance = absf(s->offset);
            int forward_velocity = s->offset * s->velocity > 0;
            int reversing = s->offset * s->velocity < 0 && absf(s->velocity) > 700;
            if (s->dragging && !reversing && (distance >= width * 0.25f ||
                (distance >= 32 && forward_velocity && absf(s->velocity) >= 700)))
                step = s->offset < 0 ? 1 : -1;
        }
        s->tracking = s->dragging = 0; s->blocked = 0;
        return step;
    }
    if (contacts != 1) { s->blocked = 1; return 0; }
    if (s->blocked) return 0;
    if (!s->tracking) {
        if (!pressed || x < 104 || x >= 960 || y < 32 || y >= 544) return 0;
        vt_home_swipe_reset(s);
        s->tracking = 1; s->pointer = pointer; s->category = category;
        s->start_x = s->last_x = x; s->start_y = s->last_y = y; s->last_us = now;
        return 0;
    }
    if (pointer != s->pointer) { s->blocked = 1; return 0; }
    movement(s, x, y, now, width);
    return 0;
}
void vt_home_settle_begin(VtHomeSettle *s, float from, float to, uint64_t now) {
    s->from = s->offset = from; s->to = to; s->started_us = now;
    s->duration_us = 260000; s->active = 1; s->smooth=0;
}
float vt_home_settle_update(VtHomeSettle *s, uint64_t now) {
    if (!s->active) return s->offset;
    float t = (now - s->started_us) / (float)s->duration_us;
    if (t >= 1) { s->active = 0; return s->offset = s->to; }
    float remaining = 1 - t;
    float eased = s->smooth ? t*t*t*(t*(t*6-15)+10) : 1 - remaining * remaining * remaining * remaining * remaining;
    return s->offset = s->from + (s->to - s->from) * eased;
}
int vt_home_flight_begin(VtHomeFlight *flight, VtHomeSettle *settle,
    int from, int target, int origin_pane, float width, uint64_t now) {
    if (from < 0 || from > 4 || target < 0 || target > 4 || from == target ||
        origin_pane < 0 || origin_pane > 1 || width <= 0) return 0;
    flight->from = from; flight->target = target;
    flight->origin_pane = origin_pane; flight->active = 1;
    int pages = target > from ? target - from : from - target;
    vt_home_settle_begin(settle, 0, (from - target) * width, now);
    settle->smooth = 1;
    settle->duration_us += (pages - 1) * 80000;
    return 1;
}
void vt_home_flight_frame(const VtHomeFlight *flight, float offset, float width,
    VtHomeFlightFrame *frame) {
    int step = flight->target > flight->from ? 1 : -1;
    int pages = step * (flight->target - flight->from);
    float travel = -step * offset;
    if (travel < 0) travel = 0;
    if (travel > pages * width) travel = pages * width;
    int segment = (int)(travel / width);
    if (segment >= pages) segment = pages - 1;
    int pane = flight->origin_pane ^ (segment & 1);
    frame->category[pane] = flight->from + step * segment;
    frame->category[1-pane] = frame->category[pane] + step;
    frame->x[pane] = -step * (travel - segment * width);
    frame->x[1-pane] = frame->x[pane] + step * width;
}
int vt_home_flight_destination(const VtHomeFlight *flight) {
    int pages = flight->target - flight->from;
    if (pages < 0) pages = -pages;
    return flight->origin_pane ^ (pages & 1);
}
