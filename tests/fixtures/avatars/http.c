#include "net/http.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static char *reply;
static int calls;
void avatar_mock(const char *body) { free(reply);reply=strdup(body);calls=0; }
int avatar_calls(void) { return calls; }
const char *yt_region_hl(void) { return "zh-TW"; }
const char *yt_region_gl(void) { return "TW"; }
int yt_video_id_valid(const char *id) { return id && strlen(id)==11; }
void http_buf_free(http_buf_t *b) { free(b->data);memset(b,0,sizeof *b); }
int http_post(const char *url,const char *type,const void *body,size_t size,
 const char *const *headers,volatile int *cancel,http_buf_t *out,long *status) {
    (void)size;
    if(strcmp(url,"https://www.youtube.com/youtubei/v1/next?prettyPrint=false") || strcmp(type,"application/json") ||
        !strstr(body,"\"videoId\":\"aqz-KE-bpKQ\"") || !strstr(body,"\"clientName\":\"WEB\"")) abort();
    for(int i=0;headers && headers[i];++i) if(!strncmp(headers[i],"Authorization:",14)) abort();
    ++calls;out->data=strdup(reply);out->len=strlen(reply);out->cap=out->len+1;*status=200;
    return cancel && *cancel ? -1 : 0;
}
