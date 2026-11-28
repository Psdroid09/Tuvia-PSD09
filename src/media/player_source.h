/* GPL-3.0-only. Stable source storage shared by both frontends. */
#ifndef VT_PLAYER_SOURCE_H
#define VT_PLAYER_SOURCE_H
#include "media/hls.h"
#include "media/remote_stream.h"
/* One playable source, in either of the two shapes this app can open:
 *  - a progressive MP4 over an HTTPS range stream (YouTube's direct 360p
 *    formats, and the HD server's muxed file), or
 *  - YouTube's HLS, which is the app's own route to 720p and to live. On
 *    demand that is two playlists, one per media type, each fetched by its
 *    own cursor; live is one muxed playlist that both cursors read (see
 *    hls_muxed, and media/hls.h for why the two differ).
 * The decoder captures the factory addresses, so a PlayerSource must live in
 * stable storage for the whole playback — never a stack temporary. */
typedef struct {
    int is_hls;
    /* The chosen HLS variant carries both streams in one playlist, so
     * hls_audio is unused and hls_video serves both decoder cursors. */
    int hls_muxed;
    VtRemoteStreamFactory remote;
    VtHlsStreamFactory hls_video;
    VtHlsStreamFactory hls_audio;
} PlayerSource;

/* url is a media URL, or an HLS master playlist URL when is_hls. max_fps
 * (0 = no limit) caps the frame rate of the HLS variant picked — see
 * vt_hls_pick; live streams pass 30 because their 720p is usually 60. */
int player_source_init(PlayerSource *source, const char *url, int is_hls,
                       int max_fps, volatile int *cancel);
int player_source_init_with_limit(PlayerSource *source, const char *url, int is_hls,
                                  int max_height, int max_fps, volatile int *cancel);
/* Open an already selected HLS variant without resolving its master again. */
int player_source_init_hls_variant(PlayerSource *source, const char *video_url,
                                   const char *audio_url, volatile int *cancel);
void player_source_term(PlayerSource *source);
/* Fills in the stream fields of a decoder config from this source. */
void player_source_apply(const PlayerSource *source,
                         VtDecoderPlayerConfig *config);
/* Repoints the stream-level cancel flag (see commit_prepared_switch). */
void player_source_repoint_cancel(PlayerSource *source, volatile int *cancel);


#endif
