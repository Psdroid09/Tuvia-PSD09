#include "net/http.h"
#include <stdlib.h>
#include <string.h>
static const void *reply, *image;
static size_t reply_size, image_size;
static int transport, cancel_after, get_calls;
static long status_code;
static char sent[4096];
void qr_mock_reply(const void *data, size_t size, long status, int ret, int cancel) {
    reply=data;reply_size=size;status_code=status;transport=ret;cancel_after=cancel;get_calls=0;
}
void qr_mock_image(const void *data, size_t size) { image=data;image_size=size; }
const char *qr_mock_sent(void) { return sent; }
int qr_mock_get_calls(void) { return get_calls; }
void qr_mock_free(void *p) { free(p); }
const char *yt_region_hl(void) { return "zh-TW"; }
const char *yt_region_gl(void) { return "TW"; }
void http_buf_free(http_buf_t *out) { free(out->data);out->data=NULL;out->len=out->cap=0; }
static void copy(http_buf_t *out,const void *p,size_t size) {
    out->data=malloc(size+1);memcpy(out->data,p,size);out->data[size]=0;out->len=size;out->cap=size+1;
}
int http_post(const char *url,const char *type,const void *body,size_t size,
              const char *const *headers,volatile int *cancel,http_buf_t *out,long *status) {
    if (strcmp(url,"https://www.youtube.com/youtubei/v1/mdx/handoff") ||
        strcmp(type,"application/json") || !headers || !headers[0] || size>=sizeof sent) abort();
    memcpy(sent,body,size);sent[size]=0;copy(out,reply,reply_size);*status=status_code;
    if (cancel_after && cancel) *cancel=1;
    return transport;
}
int http_get(const char *url,const char *const *headers,volatile int *cancel,
             http_buf_t *out,long *status) {
    (void)headers;(void)cancel;
    if (strcmp(url,"https://i.ytimg.com/qr-test.png")) abort();
    ++get_calls;copy(out,image,image_size);*status=200;return 0;
}
