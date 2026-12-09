/* SPDX-License-Identifier: GPL-3.0-only
 * Tuvia PSD09: bounded recovery for read-only InnerTube operations.
 * Intended to be included by innertube.c, not linked independently.
 */
#ifndef TUVIA_PSD09_API_RECOVERY_H
#define TUVIA_PSD09_API_RECOVERY_H
#include <string.h>
#include "net/http.h"

#define PSD09_FALLBACK_MAX_BYTES (4u * 1024u * 1024u)

static int psd09_read_endpoint(const char *endpoint) {
    return !strcmp(endpoint, "search") || !strcmp(endpoint, "browse") ||
           !strcmp(endpoint, "next");
}

static int psd09_fields_rejected(const http_buf_t *out) {
    return out && out->data && out->len &&
           strstr(out->data, "Error expanding 'fields' parameter") != NULL;
}

/* At most two HTTP calls. Never replay account mutations, authentication,
 * player authorization failures or rate limits. Keep the same client and
 * headers, including any authorization already present in the original call. */
static int psd09_api_post(const char *endpoint, char *url, const char *payload,
                          const char *const *headers, volatile int *cancel,
                          http_buf_t *out, long *status) {
    if (cancel && *cancel) return -1;
    const size_t len = strlen(payload);
    int ret = http_post(url, "application/json", payload, len, headers,
                        cancel, out, status);
    if (ret < 0 || (cancel && *cancel) || !psd09_read_endpoint(endpoint))
        return ret;
    char *filter = strstr(url, "&fields=");
    if (*status == 400 && filter && psd09_fields_rejected(out)) {
        /* The original URL always puts fields last. No endpoint switching. */
        *filter = '\0';
        size_t previous_limit = out->max_len;
        if (!previous_limit || previous_limit > PSD09_FALLBACK_MAX_BYTES)
            out->max_len = PSD09_FALLBACK_MAX_BYTES;
        *status = 0;
        ret = http_post(url, "application/json", payload, len, headers,
                        cancel, out, status);
        out->max_len = previous_limit;
    } else if (*status == 502 || *status == 504) {
        /* One recovery for gateway errors; no loops, no 429/503 retries. */
        *status = 0;
        ret = http_post(url, "application/json", payload, len, headers,
                        cancel, out, status);
    }
    return ret;
}
#endif
