/* GPL-3.0-only. Shared source factories for both frontends. */
#include "media/player_source.h"
#include "log.h"
#include "yt/model.h"
#include <stdlib.h>
#include <string.h>
/* --- a playable source -------------------------------------------------- */

int player_source_init_hls_variant(PlayerSource *source, const char *video_url,
                                   const char *audio_url, volatile int *cancel) {
    memset(source, 0, sizeof *source);
    if (vt_hls_stream_factory_init(&source->hls_video, video_url, cancel) < 0) return -1;
    source->hls_muxed = !audio_url[0];
    if (!source->hls_muxed && vt_hls_stream_factory_init(&source->hls_audio, audio_url, cancel) < 0) {
        vt_hls_stream_factory_term(&source->hls_video);
        return -1;
    }
    source->is_hls = 1;
    return 0;
}

int player_source_init(PlayerSource *source, const char *url, int is_hls,
                       int max_fps, volatile int *cancel) {
    return player_source_init_with_limit(source, url, is_hls, 720, max_fps, cancel);
}

int player_source_init_with_limit(PlayerSource *source, const char *url, int is_hls,
                                  int max_height, int max_fps, volatile int *cancel) {
    if (!source || !url) return -1;
    memset(source, 0, sizeof *source);
    if (!is_hls)
        return vt_remote_stream_factory_init(&source->remote, url, cancel);

    char *master = NULL;
    if (vt_hls_fetch_master(url, cancel, &master) < 0) {
        vt_log("hls: master playlist fetch failed");
        return -1;
    }
    /* Two URLs of playlist length: heap, not stack — this runs on the
     * prepare worker thread. */
    char *video_url = malloc(YT_URL_MAX), *audio_url = malloc(YT_URL_MAX);
    int ret = -1;
    if (video_url && audio_url)
        ret = vt_hls_pick(master, max_height, max_fps, video_url, YT_URL_MAX,
                          audio_url, YT_URL_MAX);
    free(master);
    if (ret == 0) ret = player_source_init_hls_variant(source, video_url, audio_url, cancel);
    free(video_url);
    free(audio_url);
    return ret;
}

void player_source_term(PlayerSource *source) {
    if (!source) return;
    if (source->is_hls) {
        vt_hls_stream_factory_term(&source->hls_video);
        if (!source->hls_muxed) vt_hls_stream_factory_term(&source->hls_audio);
    } else {
        vt_remote_stream_factory_term(&source->remote);
    }
    source->is_hls = 0;
    source->hls_muxed = 0;
}

void player_source_apply(const PlayerSource *source,
                         VtDecoderPlayerConfig *config) {
    if (!source || !config) return;
    if (source->is_hls) {
        config->stream = source->hls_video.factory;
        /* Muxed: leaving stream_audio zeroed is what makes the decoder open
         * this same factory a second time for its audio cursor — and that
         * shared factory is what keeps each segment downloaded once and
         * handed to both. */
        if (!source->hls_muxed)
            config->stream_audio = source->hls_audio.factory;
        /* Both cursors have to resume at the same picture, and for HLS that
         * picture is a segment boundary whichever position is asked for.
         * See vt_hls_segment_start_ms. */
        if (config->start_position_ms > 0)
            config->start_position_ms =
                vt_hls_segment_start_ms(&source->hls_video,
                                        config->start_position_ms);
        /* Exact positioning is not on offer here at all: an HLS segment
         * carries exactly one keyframe, at its start, so the only picture the
         * video cursor can begin on is the one the position above already
         * names. Asking for an exact resume would make read_video_packet
         * discard that keyframe (its timestamp is not strictly past the
         * request once rounding is involved) and wait for the NEXT segment's,
         * putting video a full segment ahead of audio instead. This also
         * carries into vt_decoder_seek, which reuses the config it was opened
         * with. */
        config->approximate_seek = 1;
    } else {
        config->stream = source->remote.factory;
    }
}

void player_source_repoint_cancel(PlayerSource *source, volatile int *cancel) {
    if (!source) return;
    if (source->is_hls) {
        source->hls_video.cancel_flag = cancel;
        if (!source->hls_muxed) source->hls_audio.cancel_flag = cancel;
    } else {
        source->remote.cancel_flag = cancel;
    }
}

