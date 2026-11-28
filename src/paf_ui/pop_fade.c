/* GPL-3.0-only. See pop_fade.h. */
#include "paf_ui/pop_fade.h"

int vt_pop_fade(float ms, VtPopFade *out) {
    if (!out || ms < 0 || ms >= VT_POP_END_MS) return 0;
    if (ms < VT_POP_IN_MS) {
        const float u = ms / VT_POP_IN_MS, rest = 1.0f - u;
        const float eased = 1.0f - rest * rest * rest; /* ease-out cubic */
        out->scale = 0.6f + 0.4f * eased;
        out->alpha = eased;
    } else if (ms < VT_POP_HOLD_MS) {
        out->scale = 1.0f;
        out->alpha = 1.0f;
    } else {
        const float u = (ms - VT_POP_HOLD_MS) / (VT_POP_END_MS - VT_POP_HOLD_MS);
        out->scale = 1.0f + 0.15f * u * u; /* ease-in */
        out->alpha = 1.0f - u;
    }
    return 1;
}
