/* GPL-3.0-only. */
#include "paf_ui/launch_param.h"
#include <stdio.h>
#include <string.h>

int vt_launch_shortcut(const char *param) {
    static const struct { const char *name; int shortcut; } shortcuts[] = {
        {"search", VT_SHORTCUT_SEARCH},
        {"shorts", VT_SHORTCUT_SHORTS},
        {"subscriptions", VT_SHORTCUT_SUBSCRIPTIONS},
        {"account", VT_SHORTCUT_ACCOUNT},
    };
    static const char prefix[] = "psla:";
    if (!param || strncmp(param, prefix, sizeof prefix - 1)) return VT_SHORTCUT_NONE;
    param += sizeof prefix - 1;
    for (size_t i = 0; i < sizeof shortcuts / sizeof shortcuts[0]; ++i)
        if (!strcmp(param, shortcuts[i].name)) return shortcuts[i].shortcut;
    return VT_SHORTCUT_NONE;
}

#ifdef __vita__
#include <psp2/appmgr.h>
#include "paf_ui/runtime.h"

static uint64_t next_poll_us;

int vt_launch_param_poll(uint64_t now_us) {
    if (next_poll_us && now_us < next_poll_us) return VT_SHORTCUT_NONE;
    next_poll_us = now_us + VT_LAUNCH_PARAM_POLL_US;
    char param[1024];
    memset(param, 0, sizeof param);
    // Fails with 0x80802015 when there is no (longer a) parameter.
    if (sceAppMgrGetAppParam(param) < 0 || !param[0]) return VT_SHORTCUT_NONE;
    param[sizeof param - 1] = 0;
    char line[1100];
    snprintf(line, sizeof line, "Launch param: %s", param);
    vt_paf_log(line);
    return vt_launch_shortcut(param);
}
#endif
