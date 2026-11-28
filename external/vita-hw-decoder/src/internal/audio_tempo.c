/* GPL-3.0-only. Only the audio worker accesses this state. */
#include "audio_tempo.h"
#include <string.h>

static int drain(VtAudioTempo *s, int final, VtTempoOutput output, void *userdata) {
    while (sonicSamplesAvailable(s->stream) > 0) {
        int count = sonicReadShortFromStream(s->stream,
            s->grain + s->buffered * s->channels, VT_TEMPO_GRAIN - s->buffered);
        if (count <= 0) return -1;
        s->buffered += count;
        if (s->buffered == VT_TEMPO_GRAIN) {
            s->output_frames += s->buffered;
            uint64_t end = s->origin_us + s->output_frames * s->speed * 10000ULL / s->sample_rate;
            if (end > s->input_end_us) end = s->input_end_us;
            if (output(userdata, s->grain, end) < 0) return -1;
            s->buffered = 0;
        }
    }
    if (final && s->buffered) {
        memset(s->grain + s->buffered * s->channels, 0,
            (VT_TEMPO_GRAIN - s->buffered) * s->channels * sizeof(int16_t));
        if (output(userdata, s->grain, s->input_end_us) < 0) return -1;
        s->buffered = 0;
    }
    return 0;
}

int vt_tempo_flush(VtAudioTempo *s, VtTempoOutput output, void *userdata) {
    if (!s->stream) return 0;
    if (!sonicFlushStream(s->stream)) return -1;
    return drain(s, 1, output, userdata);
}

void vt_tempo_destroy(VtAudioTempo *s) {
    if (s->stream) sonicDestroyStream(s->stream);
    memset(s, 0, sizeof *s);
}

int vt_tempo_process(VtAudioTempo *s, const int16_t *pcm, unsigned frames,
                     unsigned sample_rate, unsigned channels, unsigned speed,
                     uint64_t pts_us, VtTempoOutput output, void *userdata) {
    if (!pcm || !sample_rate || channels < 1 || channels > 2 || speed < 50 || speed > 200)
        return -1;
    uint64_t gap = pts_us > s->input_end_us ? pts_us - s->input_end_us : s->input_end_us - pts_us;
    if (s->stream && (s->speed != speed || s->sample_rate != sample_rate ||
                      s->channels != channels || gap > 10000)) {
        if (vt_tempo_flush(s, output, userdata) < 0) return -1;
        vt_tempo_destroy(s);
    }
    if (!s->stream) {
        s->stream = sonicCreateStream(sample_rate, channels);
        if (!s->stream) return -1;
        s->sample_rate = sample_rate;
        s->channels = channels;
        s->speed = speed;
        s->origin_us = pts_us;
        sonicSetSpeed(s->stream, speed / 100.0f);
        sonicSetPitch(s->stream, 1.0f);
    }
    s->input_end_us = pts_us + (uint64_t)frames * 1000000ULL / sample_rate;
    if (!sonicWriteShortToStream(s->stream, pcm, frames)) return -1;
    return drain(s, 0, output, userdata);
}
