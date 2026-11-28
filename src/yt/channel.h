/* GPL-3.0-only. Channel browse data shared by the parser and native UI. */
#ifndef VITUBE_YT_CHANNEL_H
#define VITUBE_YT_CHANNEL_H

#include "model.h"
#include "watch_details.h"

enum { YT_CHANNEL_VIDEOS, YT_CHANNEL_SHORTS, YT_CHANNEL_PLAYLISTS,
       YT_CHANNEL_POSTS, YT_CHANNEL_INFO, YT_CHANNEL_PLAYLIST };
enum { YT_SUBSCRIPTION_UNKNOWN, YT_SUBSCRIPTION_INACTIVE, YT_SUBSCRIPTION_ACTIVE };
enum { YT_NOTIFY_UNKNOWN, YT_NOTIFY_PERSONALIZED, YT_NOTIFY_ALL, YT_NOTIFY_NONE };
#define YT_PLAYLIST_ID_MAX 128
#define YT_CHANNEL_PARAM_MAX 512
#define YT_CHANNEL_ROWS_MAX 32
#define YT_CHANNEL_POST_MAX 2048

typedef struct {
    char name[YT_CHANNEL_MAX], handle[YT_CHANNEL_MAX];
    char channel_id[YT_CHANNEL_ID_LEN], avatar[YT_AVATAR_URL_MAX];
} yt_account_profile_t;

typedef struct {
    char title[YT_CHANNEL_MAX], handle[YT_CHANNEL_MAX];
    char subscribers[YT_META_MAX], videos[YT_META_MAX];
    char avatar[YT_AVATAR_URL_MAX], banner[YT_AVATAR_URL_MAX];
    char description[YT_DESCRIPTION_MAX];
    char params[YT_CHANNEL_INFO][YT_CHANNEL_PARAM_MAX];
} yt_channel_profile_t;

typedef struct {
    char playlist_id[YT_PLAYLIST_ID_MAX];
    char text[YT_CHANNEL_POST_MAX], meta[YT_META_MAX];
    char image[YT_AVATAR_URL_MAX];
    char image_full[YT_AVATAR_URL_MAX]; /* Post viewer, separate from its small preview. */
} yt_channel_row_t;

typedef struct {
    yt_channel_profile_t profile;
    yt_channel_row_t rows[YT_CHANNEL_ROWS_MAX];
    int count;
} yt_channel_page_t;

#ifdef __cplusplus
extern "C" {
#endif
int yt_browse_channel(const char *id_or_token, const char *tab_params, int tab, int continuation,
                      volatile int *cancel, yt_video_list_t *videos, yt_channel_page_t *page);
#ifdef __cplusplus
}
#endif
#endif
