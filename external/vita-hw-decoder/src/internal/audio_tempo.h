/* GPL-3.0-only. Worker-owned pitch-preserving PCM tempo adapter. */
#ifndef VT_AUDIO_TEMPO_H
#define VT_AUDIO_TEMPO_H
#include <stdint.h>
#include <sonic.h>

#define VT_TEMPO_GRAIN 1024
typedef int (*VtTempoOutput)(void *userdata, const int16_t *pcm, uint64_t end_us);
typedef struct {
    sonicStream stream;
    unsigned sample_rate, channels, speed;
    unsigned buffered;
    uint64_t origin_us, input_end_us, output_frames;
    int16_t grain[VT_TEMPO_GRAIN * 2];
} VtAudioTempo;
int vt_tempo_process(VtAudioTempo *state, const int16_t *pcm, unsigned frames,
                     unsigned sample_rate, unsigned channels, unsigned speed,
                     uint64_t pts_us, VtTempoOutput output, void *userdata);
int vt_tempo_flush(VtAudioTempo *state, VtTempoOutput output, void *userdata);
void vt_tempo_destroy(VtAudioTempo *state);
#endif
