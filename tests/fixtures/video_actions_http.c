#include "net/http.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
static char next[8192], rating[1024], counts[1024], response[1024];
static char sent[2048], endpoint[256];
static int signed_in, posts, fallback, ryd_calls, cancelled;
static long rate_status, fallback_status, counts_status;
static time_t clock_time=1700000000;
time_t time(time_t *out) { if(out) *out=clock_time;return clock_time; }
void action_mock(const char *n, const char *r, const char *c, int login, long rs, long fs, long cs) {
    snprintf(next,sizeof next,"%s",n);snprintf(rating,sizeof rating,"%s",r);
    snprintf(counts,sizeof counts,"%s",c);snprintf(response,sizeof response,"{}");
    signed_in=login;rate_status=rs;fallback_status=fs;counts_status=cs;
    clock_time+=1000;
    posts=fallback=ryd_calls=cancelled=0;sent[0]=endpoint[0]=0;
}
void action_mock_error_body(const char *s) { snprintf(response,sizeof response,"%s",s); }
void action_mock_cancel(int value) { cancelled=value; }
const char *action_mock_sent(void) { return sent; }
const char *action_mock_endpoint(void) { return endpoint; }
int action_mock_posts(void) { return posts; }
int action_mock_fallback(void) { return fallback; }
int action_mock_ryd(void) { return ryd_calls; }
int yt_oauth_logged_in(void) { return signed_in; }
const char *yt_oauth_authorization(volatile int *cancel) { (void)cancel;return "Authorization: Bearer host-test-only"; }
const char *yt_region_hl(void) { return "zh-TW"; }
const char *yt_region_gl(void) { return "TW"; }
void http_buf_free(http_buf_t *b) { free(b->data);memset(b,0,sizeof *b); }
static void copy(http_buf_t *b,const char *s) { b->len=strlen(s);b->cap=b->len+1;b->data=strdup(s); }
static int has_auth(const char *const *h) {
    if (h) for (int i=0;h[i];++i) if (!strcmp(h[i],"Authorization: Bearer host-test-only")) return 1;
    return 0;
}
int http_post(const char *url,const char *type,const void *body,size_t size,
 const char *const *headers,volatile int *cancel,http_buf_t *out,long *status) {
    if (strcmp(type,"application/json")) abort();
    if (cancelled && cancel) *cancel=1;
    if (strstr(url,"/next?")) { copy(out,next);*status=200;return 0; }
    if (!has_auth(headers)) abort();
    if (strstr(url,"/videos/rate?")) { ++fallback;copy(out,response);*status=fallback_status;return 0; }
    ++posts;snprintf(endpoint,sizeof endpoint,"%s",url);
    if (size>=sizeof sent) abort();
    memcpy(sent,body,size);sent[size]=0;
    copy(out,response);*status=rate_status;return 0;
}
int http_get(const char *url,const char *const *headers,volatile int *cancel,http_buf_t *out,long *status) {
    if (cancelled && cancel) *cancel=1;
    if (strstr(url,"returnyoutubedislikeapi.com/votes?")) {
        if (headers) abort();
        ++ryd_calls;copy(out,counts);*status=counts_status;return 0;
    }
    if (!strstr(url,"/videos/getRating?") || !has_auth(headers)) abort();
    copy(out,rating);*status=200;return 0;
}
