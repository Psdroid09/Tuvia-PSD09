/* GPL-3.0-only. Reuse the tested axis lock, flick policy and nonlinear easing. */
#include "paf_ui/watch_pager.h"
#include <string.h>
enum { PANEL_WIDTH = 384, TAB_WIDTH = 192, TAB_BOTTOM = 96 };
void vt_watch_pager_reset(VtWatchPager *p, int page) {
    memset(p, 0, sizeof *p);
    p->page = p->target = page ? 1 : 0;
    p->position = (float)p->page;
}
int vt_watch_pager_busy(const VtWatchPager *p) {
    return p->swipe.dragging || p->motion.active;
}
void vt_watch_pager_select(VtWatchPager *p, int page, uint64_t now) {
    if (page < 0 || page > 1 || p->swipe.tracking) return;
    p->target = page;
    if (p->position == page) { p->page = page; p->motion.active = 0; return; }
    vt_home_settle_begin(&p->motion, p->position * PANEL_WIDTH, page * PANEL_WIDTH, now);
    p->motion.smooth = 1;
    p->click_until = now + p->motion.duration_us + 120000;
}
int vt_watch_pager_touch(VtWatchPager *p, int contacts, int pointer, int pressed,
    float x, float y, uint64_t now) {
    if (p->motion.active) return 0;
    if (!p->swipe.tracking && contacts &&
        (x < 576 || x >= 960 || y < 32 || y >= 544)) return 0;
    // The touch origin selects the interaction for the entire gesture.
    // Grab the tab to move it directly, or swipe the list to move its pages.
    const int on_tab = (p->swipe.tracking ? p->swipe.start_y : y) < TAB_BOTTOM;
    const float width = on_tab ? TAB_WIDTH : PANEL_WIDTH;
    const int direction = on_tab ? -1 : 1;
    const int edge = (p->page != on_tab) ? 4 : 0;
    int dragging = p->swipe.dragging;
    /* Home's two outer endpoints supply precisely the two Watch edge clamps. */
    int step = vt_home_swipe_update(&p->swipe, contacts, pointer, pressed, x, y, now, edge, width);
    if (!dragging && !p->swipe.dragging && !step) return 0;
    p->position = p->page - direction * p->swipe.offset / width;
    p->click_until = now + 120000;
    if (!contacts || p->swipe.blocked) {
        p->target = p->page + direction * step;
        vt_home_settle_begin(&p->motion, p->position * PANEL_WIDTH,
                             p->target * PANEL_WIDTH, now);
        p->swipe.dragging = 0;
    }
    return 1;
}
float vt_watch_pager_tick(VtWatchPager *p, uint64_t now) {
    if (p->motion.active) {
        p->position = vt_home_settle_update(&p->motion, now) / PANEL_WIDTH;
        if (!p->motion.active) p->page = p->target;
    }
    return p->position;
}
