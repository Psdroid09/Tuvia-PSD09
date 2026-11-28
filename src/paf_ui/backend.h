/* GPL-3.0-only. C boundary: no PAF types/allocators cross into the backend. */
#ifndef VT_PAF_BACKEND_H
#define VT_PAF_BACKEND_H
#include "paf_ui/request.h"
#include "yt/oauth.h"
#include "yt/video_actions.h"
#include "yt/comments.h"
#include "yt/watch_details.h"
#include "yt/channel.h"
#include "media/vita_decoder.h"
#include "media/live_window.h"
#include "store.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int count;
    char items[VT_SEARCHES_MAX][VT_SEARCH_QUERY_CAPACITY];
} PbSearchHistory;
enum { PB_HISTORY_PREVIEW_COUNT = 8 };
enum { PB_QUALITY_COUNT = 5 };
extern const int pb_quality_levels[PB_QUALITY_COUNT];
typedef struct {
    int kind, result, option, logged_in;
    unsigned quality_mask;
    uint64_t generation;
    char error[256];
    char video_id[YT_VIDEO_ID_LEN];
    char channel_id[YT_CHANNEL_ID_LEN];
    int subscription_state;
    int notification_state;
    char avatar_key[YT_AVATAR_URL_MAX + 16], avatar_url[YT_AVATAR_URL_MAX];
    yt_video_actions_t actions;
    yt_watch_details_t details;
    yt_comments_page_t comments;
    yt_video_list_t videos;
    yt_search_page_t search;
    int download_itags[YT_LIST_MAX];
    yt_channel_list_t channels;
    yt_channel_page_t channel;
    yt_account_profile_t account;
    yt_device_auth_t auth;
    PbSearchHistory search_history;
    yt_video_t recent_history[PB_HISTORY_PREVIEW_COUNT];
    int recent_history_count;
    void *image;
    size_t image_size;
} PbResult;
/* One serialized worker owns API/auth state. Results remain valid until submit.
 * Main thread must detach/finish its video texture before OPEN/STOP/SEEK/QUALITY.
 * A cancel never frees decoder memory; the next STOP does so on the worker. */
int pb_start(void);
int pb_submit(const PbRequest *request);
const PbResult *pb_poll(void);
void pb_cancel(void);
void pb_shutdown(void);
VtDecoderPlayer *pb_player(void);
void pb_speed(int percent);
const yt_stream_t *pb_stream_info(void);
int pb_quality(void);
int pb_preference(int setting);
int pb_live_window(VtLiveWindow *window);
void pb_pause(int paused);
/* Demo mode from the Debug menu: the home feed keeps only Latin-script videos
 * (demo_filter.h). Stored as a marker file; set returns 0 on success. */
int pb_demo_mode(void);
int pb_set_demo_mode(int on);
#ifdef __cplusplus
}
#endif
#endif
