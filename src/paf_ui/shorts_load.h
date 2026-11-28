/* GPL-3.0-only. Present information before opening the video source. */
#ifndef VT_SHORTS_LOAD_H
#define VT_SHORTS_LOAD_H
#include "paf_ui/request.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int pending, details, avatar, counts;
    char video_id[YT_VIDEO_ID_LEN];
} VtShortsLoad;
void vt_shorts_load_begin(VtShortsLoad *state,const char *id);
int vt_shorts_load_next(const VtShortsLoad *state);
void vt_shorts_load_complete(VtShortsLoad *state,int kind,const char *id);
#ifdef __cplusplus
}
#endif
#endif
