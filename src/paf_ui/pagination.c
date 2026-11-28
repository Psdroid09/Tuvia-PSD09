/* GPL-3.0-only. Keep metadata in sync with the native list's scrollback. */
#include "paf_ui/pagination.h"
#include <string.h>

void vt_video_feed_replace(VtVideoFeed *feed, const yt_video_list_t *page) {
    feed->count = page->count;
    memcpy(feed->items, page->items, (size_t)page->count * sizeof feed->items[0]);
    strcpy(feed->continuation, page->continuation);
    feed->continuation_source = page->continuation_source;
}

int vt_video_feed_append(VtVideoFeed *feed, const yt_video_list_t *page) {
    int accepted[YT_LIST_MAX];
    int count = 0;
    for (int i = 0; i < page->count; ++i) {
        const char *id = page->items[i].video_id;
        int duplicate = !id[0];
        for (int j = 0; j < feed->count && !duplicate; ++j)
            duplicate = !strcmp(id, feed->items[j].video_id);
        for (int j = 0; j < count && !duplicate; ++j)
            duplicate = !strcmp(id, page->items[accepted[j]].video_id);
        if (!duplicate) accepted[count++] = i;
    }

    int drop = feed->count + count - VT_PAGED_VIDEO_LIMIT;
    if (drop > 0) {
        // Discard whole grid rows so retained cards keep their columns.
        drop = (drop + 2) / 3 * 3;
        feed->count -= drop;
        memmove(feed->items, feed->items + drop, (size_t)feed->count * sizeof feed->items[0]);
    } else drop = 0;
    for (int i = 0; i < count; ++i)
        feed->items[feed->count++] = page->items[accepted[i]];

    if (count && strcmp(feed->continuation, page->continuation))
        strcpy(feed->continuation, page->continuation);
    else feed->continuation[0] = '\0';
    return drop;
}
