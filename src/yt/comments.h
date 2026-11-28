/* GPL-3.0-only. Read-only WEB comment continuations, isolated from video feeds. */
#ifndef VITUBE_YT_COMMENTS_H
#define VITUBE_YT_COMMENTS_H
#include "yt/model.h"
#ifdef __cplusplus
extern "C" {
#endif
#define YT_COMMENT_PAGE_MAX 20
#define YT_COMMENT_TOKEN_MAX 4096
typedef struct {
    char id[128], author[128], published[96], likes[48], replies[64];
    char text[4096], reply_token[YT_COMMENT_TOKEN_MAX];
    char avatar_url[YT_AVATAR_URL_MAX];
    int truncated;
} yt_comment_t;
typedef struct {
    yt_comment_t items[YT_COMMENT_PAGE_MAX];
    int count;
    char continuation[YT_COMMENT_TOKEN_MAX];
    char sort_tokens[2][YT_COMMENT_TOKEN_MAX];
    char message[256];
} yt_comments_page_t;
int yt_comments_get(const char *video_id, const char *token, int newest,
                    volatile int *cancel, yt_comments_page_t *out);
/* Exposed for schema fixtures; initial=1 restricts tokens to comment containers. */
int yt_comments_parse(const char *data, size_t size, int initial, yt_comments_page_t *out);
const char *yt_comments_error(void);
#ifdef __cplusplus
}
#endif
#endif
