"""Check tempo duration, pitch, clock continuity and cancellation on a host."""
import ctypes
import math
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p,
                         ctypes.POINTER(ctypes.c_int16), ctypes.c_uint64)


class AudioTempoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc')
        if not cc:
            raise unittest.SkipTest('A host C compiler is required')
        scratch = ROOT / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        cls.work = tempfile.TemporaryDirectory(dir=scratch)
        wrapper = Path(cls.work.name) / 'tempo_test.c'
        wrapper.write_text('''#include "audio_tempo.h"
#include <stdlib.h>
void *tempo_new(void) { return calloc(1, sizeof(VtAudioTempo)); }
void tempo_free(VtAudioTempo *s) { vt_tempo_destroy(s); free(s); }
''')
        library = Path(cls.work.name) / 'tempo.so'
        subprocess.run([cc, '-shared', '-fPIC', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter',
                        '-I' + str(ROOT / 'external/vita-hw-decoder/src/internal'),
                        '-I' + str(ROOT / 'external/sonic'), str(wrapper),
                        str(ROOT / 'external/vita-hw-decoder/src/internal/audio_tempo.c'),
                        str(ROOT / 'external/sonic/sonic.c'), '-lm', '-o', str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.tempo_new.restype = ctypes.c_void_p
        cls.lib.tempo_free.argtypes = [ctypes.c_void_p]
        cls.lib.vt_tempo_process.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
            ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint,
            ctypes.c_uint64, OUTPUT, ctypes.c_void_p]
        cls.lib.vt_tempo_flush.argtypes = [ctypes.c_void_p, OUTPUT, ctypes.c_void_p]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def stream(self, speeds, channels=2, rate=44100, reject_after=None):
        state = self.lib.tempo_new()
        self.assertTrue(state)
        samples, source, times = [], [], []
        @OUTPUT
        def emit(_, pcm, end):
            times.append(end)
            samples.extend(pcm[:1024 * channels])
            return -1 if reject_after and len(times) >= reject_after else 0
        try:
            frame = 0
            for speed, packets in speeds:
                for _ in range(packets):
                    values = [round(10000 * math.sin(2 * math.pi * 440 * (frame + i) / rate))
                              * (1 if ch == 0 else -1)
                              for i in range(1024) for ch in range(channels)]
                    source.extend(values)
                    pcm = (ctypes.c_int16 * len(values))(*values)
                    ret = self.lib.vt_tempo_process(state, pcm, 1024, rate, channels,
                                                   speed, frame * 1000000 // rate, emit, None)
                    frame += 1024
                    if ret < 0:
                        self.assertIsNotNone(reject_after)
                        return samples, source, times
            self.assertEqual(self.lib.vt_tempo_flush(state, emit, None), 0)
            self.assertLessEqual(abs(times[-1] - frame * 1000000 // rate), 1)
            self.assertEqual(times, sorted(times))
            return samples, source, times
        finally:
            self.lib.tempo_free(state)

    def test_normal_speed_preserves_pcm_exactly(self):
        for channels in (1, 2):
            with self.subTest(channels=channels):
                samples, source, _ = self.stream([(100, 32)], channels)
                self.assertEqual(samples, source)

    def test_all_rates_change_duration_and_preserve_pitch(self):
        for speed in (50, 75, 125, 150, 175, 200):
            for channels in (1, 2):
                with self.subTest(speed=speed, channels=channels):
                    samples, source, _ = self.stream([(speed, 32)], channels)
                    expected = len(source) / channels * 100 / speed
                    self.assertLess(abs(len(samples) / channels - expected), 1100)
                    # Exclude start/end padding; a 440 Hz input must retain pitch.
                    mono = samples[channels * 2000:-channels * 2000:channels]
                    crossings = sum(a <= 0 < b for a, b in zip(mono, mono[1:]))
                    measured = crossings * 44100 / (len(mono) - 1)
                    self.assertLess(abs(measured - 440), 10)

    def test_midstream_speed_changes_preserve_clock_and_duration(self):
        samples, _, times = self.stream([(100, 16), (200, 16), (50, 16)])
        expected = 16 * 1024 * (1 + 0.5 + 2)
        self.assertLess(abs(len(samples) / 2 - expected), 3 * 1024)
        self.assertTrue(any(abs(t - 16 * 1024 * 1000000 // 44100) <= 1 for t in times))

    def test_output_cancellation_stops_processing(self):
        _, _, times = self.stream([(50, 32)], reject_after=3)
        self.assertEqual(len(times), 3)


if __name__ == '__main__':
    unittest.main()
