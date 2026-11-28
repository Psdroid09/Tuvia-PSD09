/* GPL-3.0-only. Launch parameters from LiveArea buttons (psla:<param>). */
#ifndef VT_LAUNCH_PARAM_H
#define VT_LAUNCH_PARAM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* LiveArea shortcuts. The values match the app's own action ids: 0 is the
 * search button and 2..4 the Shorts, Subscriptions and Account tabs. */
enum {
    VT_SHORTCUT_NONE = -1,
    VT_SHORTCUT_SEARCH = 0,
    VT_SHORTCUT_SHORTS = 2,
    VT_SHORTCUT_SUBSCRIPTIONS = 3,
    VT_SHORTCUT_ACCOUNT = 4
};

/* The shortcut a launch parameter such as "psla:shorts" asks for. */
int vt_launch_shortcut(const char *param);

/* Reads the app's launch parameter at most every VT_LAUNCH_PARAM_POLL_US.
 * The system clears it once read, so each LiveArea button press shows up
 * exactly once, at cold start or while the app was suspended. Returns the
 * shortcut it asks for, or VT_SHORTCUT_NONE. */
enum { VT_LAUNCH_PARAM_POLL_US = 500000 };
int vt_launch_param_poll(uint64_t now_us);

#ifdef __cplusplus
}
#endif

#endif
