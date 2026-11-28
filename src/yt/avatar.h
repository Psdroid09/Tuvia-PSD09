/* GPL-3.0-only. Avatar extraction never falls back to video cover images. */
#ifndef VITUBE_YT_AVATAR_H
#define VITUBE_YT_AVATAR_H
#include <stddef.h>
#include "yt/model.h"
typedef struct json_t json_t;
#ifdef __cplusplus
extern "C" {
#endif
int yt_avatar_url(char *out, size_t cap, const char *url);
void yt_avatar_pick(char *out, size_t cap, json_t *image);
/* Rewrites a Google image URL's "=s<size>" option to px; 0 if it has none. */
int yt_avatar_resize(char *url, size_t cap, unsigned px);
void yt_avatar_video(char *out, size_t cap, json_t *renderer);
void yt_avatar_owner(char *out, size_t cap, json_t *root);
int yt_avatar_image_valid(const void *data, size_t size);
int yt_image_valid(const void *data, size_t size, unsigned max_dimension);
int yt_avatar_lookup(const char *video_id, volatile int *cancel, char *url, size_t cap);
#ifdef __cplusplus
}
#endif
#endif
