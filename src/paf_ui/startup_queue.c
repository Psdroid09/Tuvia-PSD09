/* GPL-3.0-only. Only PB_INIT may run before startup completes successfully. */
#include "paf_ui/startup_queue.h"
int pb_startup_defer(PbStartupQueue *state, const PbRequest *request) {
    if (request->kind == PB_INIT || state->ready) return 0;
    state->deferred = *request;
    state->has_deferred = 1;
    return 1;
}
int pb_startup_complete(PbStartupQueue *state, int success, PbRequest *replay) {
    state->ready = success != 0;
    if (!state->ready || !state->has_deferred) return 0;
    *replay = state->deferred;
    state->has_deferred = 0;
    return 1;
}
