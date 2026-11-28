/* GPL-3.0-only. One independent streaming download; no decoder/API ownership. */
#ifndef VITUBE_DOWNLOAD_H
#define VITUBE_DOWNLOAD_H
#include <stdint.h>
#include "net/saved_video.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { VT_DOWNLOAD_IDLE, VT_DOWNLOAD_RUNNING, VT_DOWNLOAD_DONE,
       VT_DOWNLOAD_FAILED, VT_DOWNLOAD_CANCELLED };
typedef struct {
    int state, itag;
    uint64_t received, total, generation;
    char video_id[YT_VIDEO_ID_LEN], title[YT_TITLE_MAX];
    char path[192], error[192];
} VtDownloadStatus;
/* Called on the API worker, never on PAF. Format must be muxed MP4. */
int vt_download_start(const yt_video_t *video, const yt_format_t *format,
                      const yt_watch_details_t *details, const yt_comments_page_t *comments,
                      const void *cover, size_t cover_size);
void vt_download_status(VtDownloadStatus *out);
void vt_download_snapshot(VtDownloadStatus *out, yt_video_t *video);
int vt_download_copy_cover(uint64_t generation, void **cover, size_t *size);
void vt_download_cancel(void);
void vt_download_cancel_generation(uint64_t generation);
void vt_download_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
