/* GPL-3.0-only. Initialization cannot be replaced by ordinary UI requests. */
#ifndef VT_PAF_STARTUP_QUEUE_H
#define VT_PAF_STARTUP_QUEUE_H
#include "paf_ui/request.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int ready, has_deferred;
    PbRequest deferred;
} PbStartupQueue;
/* Returns 1 when request was deferred, leaving the real worker queue alone. */
int pb_startup_defer(PbStartupQueue *state, const PbRequest *request);
/* Success releases the most recent deferred request, preserving its payload. */
int pb_startup_complete(PbStartupQueue *state, int success, PbRequest *replay);
#ifdef __cplusplus
}
#endif
#endif
