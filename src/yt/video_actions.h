/* GPL-3.0-only. Watch-page ratings; owned by the serialized API worker. */
#ifndef VITUBE_VIDEO_ACTIONS_H
#define VITUBE_VIDEO_ACTIONS_H
#include "yt/model.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { YT_RATING_NONE, YT_RATING_LIKE, YT_RATING_DISLIKE };
typedef struct {
    int rating, rating_known;
    char likes[YT_META_MAX], dislikes[YT_META_MAX];
} yt_video_actions_t;
int yt_video_id_valid(const char *id);
int yt_video_actions_get(const char *id, volatile int *cancel, yt_video_actions_t *out);
int yt_video_rate(const char *id, int rating, volatile int *cancel);
const char *yt_video_actions_error(void);
#ifdef __cplusplus
}
#endif
#endif
