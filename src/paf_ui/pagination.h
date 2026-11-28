/* GPL-3.0-only. Bounded scrollback for native video grids. */
#ifndef VT_PAF_PAGINATION_H
#define VT_PAF_PAGINATION_H
#include "yt/model.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { VT_PAGED_VIDEO_LIMIT = 240 };
typedef struct {
    yt_video_t items[VT_PAGED_VIDEO_LIMIT];
    int count;
    char continuation[YT_CONTINUATION_MAX];
    int continuation_source;
} VtVideoFeed;
void vt_video_feed_replace(VtVideoFeed *feed, const yt_video_list_t *page);
/* Append in server order and return the number of oldest rows removed. */
int vt_video_feed_append(VtVideoFeed *feed, const yt_video_list_t *page);
#ifdef __cplusplus
}
#endif
#endif
