/* GPL-3.0-only. The server's complete DVR index, separate from decoder windows. */
#ifndef VT_LIVE_DVR_H
#define VT_LIVE_DVR_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint64_t start_us, duration_us, sequence, audio_lmt, video_lmt;
    unsigned discontinuities, discontinuity;
} VtDvrSegment;
typedef struct VtLiveDvr {
    VtDvrSegment *segments;
    size_t count, capacity;
    char *prefix;
    uint64_t depth_us;
} VtLiveDvr;
VtLiveDvr *vt_live_dvr_parse(const char *mpd, const char *muxed_segment);
void vt_live_dvr_free(VtLiveDvr *index);
/* Append the actual new entries in a live HLS reload, never guesses missing segments. */
int vt_live_dvr_append(VtLiveDvr *index, const char *playlist);
size_t vt_live_dvr_find(const VtLiveDvr *index, uint64_t position_ms);
size_t vt_live_dvr_oldest(const VtLiveDvr *index);
int vt_live_dvr_sequence(const char *url, uint64_t *sequence);
char *vt_live_dvr_url(const VtLiveDvr *index, uint64_t sequence);
char *vt_live_dvr_playlist(const VtLiveDvr *index, size_t first, size_t count, int ended);
#endif
