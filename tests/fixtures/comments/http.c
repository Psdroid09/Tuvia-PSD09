#include "net/http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char *responses[4], sent[4][8192];
static long statuses[4];
static int calls, cancel_after;
void comments_mock_reset(void) {
    for (int i = 0; i < 4; ++i) { free(responses[i]); responses[i] = NULL; sent[i][0] = 0; statuses[i] = 200; }
    calls = cancel_after = 0;
}
void comments_mock_reply(int index, const char *body, long status) {
    free(responses[index]); responses[index] = strdup(body); statuses[index] = status;
}
void comments_mock_cancel(int value) { cancel_after = value; }
int comments_mock_calls(void) { return calls; }
const char *comments_mock_sent(int index) { return sent[index]; }
const char *yt_region_hl(void) { return "zh-TW"; }
const char *yt_region_gl(void) { return "TW"; }
int yt_video_id_valid(const char *id) { return id && strlen(id) == 11 && strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == 11; }
void http_buf_free(http_buf_t *b) { free(b->data); memset(b, 0, sizeof *b); }
int http_post(const char *url, const char *type, const void *body, size_t size,
    const char *const *headers, volatile int *cancel, http_buf_t *out, long *status) {
    if (strcmp(url, "https://www.youtube.com/youtubei/v1/next?prettyPrint=false") ||
        strcmp(type, "application/json") || calls >= 4 || size >= sizeof sent[0]) abort();
    int web = 0;
    for (int i = 0; headers && headers[i]; ++i) {
        if (!strcmp(headers[i], "X-Youtube-Client-Name: 1")) web = 1;
        if (!strncmp(headers[i], "Authorization:", 14)) abort();
    }
    if (!web || !responses[calls]) abort();
    memcpy(sent[calls], body, size); sent[calls][size] = 0;
    out->data = strdup(responses[calls]); out->len = strlen(out->data); out->cap = out->len + 1;
    *status = statuses[calls++];
    if (cancel_after && calls >= cancel_after && cancel) *cancel = 1;
    return 0;
}
