#include "paf_ui/history_preview.h"
#include <assert.h>

int main() {
    HistoryPreview preview{};
    static PbResult result;
    result.logged_in = 1;
    result.kind = PB_INIT;
    result.recent_history_count = 1;
    strcpy(result.recent_history[0].video_id, "local-video");
    assert(preview.update(result, false));
    assert(preview.account_status == HistoryPreview::AccountStatus::Pending);
    assert(!preview.visible(true).count && preview.visible(false).count == 1);

    result.kind = PB_ACCOUNT_HISTORY;
    result.result = -1;
    assert(preview.update(result, false));
    assert(preview.account_status == HistoryPreview::AccountStatus::Failed && !preview.visible(true).count);

    result.result = 0;
    result.videos.continuation_source = YT_PAGE_HISTORY;
    assert(preview.update(result, false));
    assert(preview.account_status == HistoryPreview::AccountStatus::Ready && !preview.visible(true).count);

    result.videos.count = PB_HISTORY_PREVIEW_COUNT + 1;
    strcpy(result.videos.items[0].video_id, "cloud-video");
    assert(preview.update(result, false));
    assert(preview.visible(true).count == PB_HISTORY_PREVIEW_COUNT);

    result.videos.count = 0;
    assert(preview.update(result, false));
    assert(preview.visible(true).count == PB_HISTORY_PREVIEW_COUNT);
    assert(!strcmp(preview.visible(true).items[0].video_id, "cloud-video"));

    result.kind = PB_OPEN;
    result.recent_history_count = 0;
    assert(preview.update(result, false));
    assert(!strcmp(preview.visible(true).items[0].video_id, "cloud-video"));

    result.kind = PB_HISTORY;
    result.videos.continuation_source = YT_PAGE_NONE;
    result.videos.count = 1;
    strcpy(result.videos.items[0].video_id, "local-later");
    assert(preview.update(result, false));
    assert(!strcmp(preview.visible(true).items[0].video_id, "cloud-video"));

    result.videos.continuation_source = YT_PAGE_HISTORY;
    strcpy(result.videos.items[0].video_id, "cloud-later");
    strcpy(result.videos.continuation, "older-history");
    assert(preview.update(result, false));
    assert(preview.visible(true).count == PB_HISTORY_PREVIEW_COUNT);
    result.videos.continuation[0] = 0;
    assert(!preview.update(result, true));
    assert(!strcmp(preview.visible(true).items[0].video_id, "cloud-video"));
    assert(preview.update(result, false));
    assert(preview.visible(true).count == 1 && !strcmp(preview.visible(true).items[0].video_id, "cloud-later"));

    result.kind = PB_LOGOUT;
    result.logged_in = 0;
    result.recent_history_count = 1;
    strcpy(result.recent_history[0].video_id, "local-later");
    assert(preview.update(result, false));
    assert(preview.account_status == HistoryPreview::AccountStatus::Pending && !preview.visible(true).count);
    assert(!strcmp(preview.visible(false).items[0].video_id, "local-later"));
}
