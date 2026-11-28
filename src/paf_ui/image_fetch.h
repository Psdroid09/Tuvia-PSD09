/* GPL-3.0-only. Image downloads on their own thread, apart from the backend.
 *
 * The backend worker serves one request at a time, so images used to wait
 * for every API call and only went out while it was idle. This worker owns
 * a separate persistent vita-https client (never http.c, whose reused
 * handle belongs to the backend thread) and serves a short FIFO of plain
 * image GETs. The UI thread submits and polls; decoding and textures stay
 * on the UI thread. */
#ifndef VT_PAF_IMAGE_FETCH_H
#define VT_PAF_IMAGE_FETCH_H
#include "yt/model.h"
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
    VT_IMAGE_PENDING_MAX = 12,     /* queued + in flight, all kinds */
    VT_IMAGE_SLOTS = 20,           /* also holds finished, not yet polled */
    VT_IMAGE_BYTES_MAX = 1024 * 1024,
    VT_IMAGE_TAG_MAX = YT_AVATAR_URL_MAX + 16
};
typedef struct {
    int kind, option, result;      /* result: 0 ok, -1 failed */
    uint64_t generation;
    char video_id[YT_VIDEO_ID_LEN];
    char url[YT_AVATAR_URL_MAX];   /* as submitted */
    char tag[VT_IMAGE_TAG_MAX];    /* caller's opaque key, e.g. an avatar binding */
    void *image;                   /* malloc'd; the poller frees it */
    size_t image_size;
} VtImageResult;
/* Requires vita_https_init() (done by http_init). Idempotent. */
int vt_image_start(void);
/* Cancels the transfer in flight and frees everything not yet polled. */
void vt_image_shutdown(void);
/* 1 queued; 0 the same kind/option/generation/video/URL is already queued,
 * in flight or waiting to be polled; -1 when the queue is full, the worker
 * is not running, or input is bad. tag and video_id may be NULL. */
int vt_image_submit(int kind, int option, uint64_t generation, const char *video_id, const char *url,
                    const char *tag);
/* Moves one finished download into *out (oldest first). Returns 1 or 0. */
int vt_image_poll(VtImageResult *out);
/* Queued or in flight downloads of one kind (kind < 0: every kind). */
int vt_image_pending(int kind);
/* Drops downloads of one kind (kind < 0: every kind) that have not
 * started; the one in flight still finishes. */
void vt_image_clear_pending(int kind);
#ifdef __cplusplus
}
#endif
#endif
