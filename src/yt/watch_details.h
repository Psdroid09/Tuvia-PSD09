/* GPL-3.0-only. Public watch-page metadata, separate from rating counts. */
#ifndef VITUBE_WATCH_DETAILS_H
#define VITUBE_WATCH_DETAILS_H
#include "yt/model.h"
#ifdef __cplusplus
extern "C" {
#endif
#define YT_DESCRIPTION_MAX 8192
typedef struct {
    char views[128], published[96], subscribers[96];
    char channel_id[YT_CHANNEL_ID_LEN], channel[80], avatar_url[YT_AVATAR_URL_MAX];
    char description[YT_DESCRIPTION_MAX];
    int truncated;
    char title[512], comments[YT_META_MAX];
} yt_watch_details_t;
int yt_watch_details_parse(const char *data, size_t size, yt_watch_details_t *out);
int yt_watch_details_get(const char *id, volatile int *cancel, yt_watch_details_t *out);
#ifdef __cplusplus
}
#endif
#endif
