/* ViTube — small convenience layer over vita-https. */
#ifndef VITUBE_NET_HTTP_H
#define VITUBE_NET_HTTP_H

#include <stddef.h>

typedef struct {
    char *data;   /* NUL-terminated */
    size_t len;
    size_t cap;
    size_t max_len; /* optional response byte limit; 0 = original behavior */
} http_buf_t;

void http_buf_free(http_buf_t *buf);

/* Global API client (User-Agent of the YouTube Android app). Returns 0. */
int http_init(void);
/* After http_init: keep connections alive between requests to non-media
 * hosts. Only valid when exactly one thread issues http_* calls from then
 * on (the PAF backend worker); the legacy frontend must not call this. */
int http_reuse_connections(void);
void http_shutdown(void);
int http_connected(void);

/* All calls return 0 on success (any HTTP status), <0 on transport error.
 * *status receives the HTTP status code. extra_headers is a NULL-terminated
 * list of "Name: value" strings, may be NULL. Setting *cancel_flag = 1 from
 * another thread aborts the transfer (may be NULL). */
int http_post(const char *url, const char *content_type, const void *body,
              size_t body_len, const char *const *extra_headers,
              volatile int *cancel_flag, http_buf_t *out, long *status);
int http_get(const char *url, const char *const *extra_headers,
             volatile int *cancel_flag, http_buf_t *out, long *status);
int http_get_stream(const char *url, const char *const *headers, volatile int *cancel_flag,
                    size_t (*write)(const void *, size_t, void *), void *opaque, long *status);

/* URL-escape helper (returns malloc'd string; caller frees with free()). */
char *http_escape(const char *text);

#endif
