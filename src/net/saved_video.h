/* GPL-3.0-only. Metadata for completed local MP4s. */
#ifndef VT_SAVED_VIDEO_H
#define VT_SAVED_VIDEO_H
#include "yt/comments.h"
#include "yt/watch_details.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { VT_SAVED_PATH_CAPACITY = 192, VT_SAVED_COVER_MAX = 1024 * 1024 };
int vt_saved_video_path(char path[VT_SAVED_PATH_CAPACITY], const char *id, int itag);
/* The download worker holds the I/O lock while publishing the sidecar and MP4. */
int vt_saved_video_write(const char *path, const yt_video_t *video,
                        const yt_watch_details_t *details, const yt_comments_page_t *comments);
void vt_saved_video_remove(const char *path);
/* Writes are serialized with MP4 publication. Reads return a malloc-owned buffer. */
int vt_saved_video_write_cover(const char *path, const void *image, size_t size);
int vt_saved_video_read_cover(const char *path, void **image, size_t *size);
void vt_saved_video_read(const char *path, yt_video_t *video, yt_watch_details_t *details,
                         yt_comments_page_t *comments);
int vt_saved_video_list(int offset, yt_video_list_t *out, int itags[YT_LIST_MAX]);

#ifdef __cplusplus
}
#endif
#endif
