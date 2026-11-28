/* Replay the first-frame queue race using the production gate/request types. */
#include "paf_ui/startup_queue.h"
#include <assert.h>
#include <string.h>
int main(void) {
    PbStartupQueue startup = {0};
    PbRequest worker = {0}, home = {0}, search = {0}, replay = {0};
    worker.kind = PB_INIT;
    home.kind = PB_HOME; home.option = 100;
    search.kind = PB_SEARCH; search.option = 102;
    strcpy(search.text, "podcast");
    strcpy(search.video.video_id, "aqz-KE-bpKQ");
    search.generation = 71; search.position = 12345;
    assert(!pb_startup_defer(&startup, &worker));
    /* First tick's automatic Home must not overwrite queued PB_INIT. */
    if (!pb_startup_defer(&startup, &home)) worker = home;
    assert(worker.kind == PB_INIT && !startup.ready);
    /* User intent can change during startup; the latest complete request wins. */
    if (!pb_startup_defer(&startup, &search)) worker = search;
    assert(worker.kind == PB_INIT && startup.has_deferred);
    /* A failed initialization cannot release a request into an unready client. */
    assert(!pb_startup_complete(&startup, 0, &replay));
    assert(!startup.ready && startup.has_deferred);
    worker.kind = PB_INIT;
    assert(!pb_startup_defer(&startup, &worker));
    assert(pb_startup_complete(&startup, 1, &replay));
    assert(startup.ready && !startup.has_deferred);
    assert(!memcmp(&replay, &search, sizeof search));
    assert(!pb_startup_complete(&startup, 1, &replay));
    assert(!pb_startup_defer(&startup, &home));
    return 0;
}
