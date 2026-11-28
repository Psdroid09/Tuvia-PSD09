"""Full remote DVR history, bounded decode windows and a fixed broadcast origin."""
import ctypes as C
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Window(C.Structure):
    _fields_ = [(name, C.c_uint64) for name in ['start', 'edge', 'session_start', 'generation']]


class Clock(C.Structure):
    _fields_ = [('generation', C.c_uint64), ('origin', C.c_uint64), ('initialized', C.c_int)]


class Segment(C.Structure):
    _fields_ = [(name, C.c_uint64) for name in ['start', 'duration', 'sequence', 'audio_lmt', 'video_lmt']] + [
        ('discontinuities', C.c_uint), ('discontinuity', C.c_uint)]


class Index(C.Structure):
    _fields_ = [('segments', C.POINTER(Segment)), ('count', C.c_size_t), ('capacity', C.c_size_t), ('prefix', C.c_char_p)]


class LiveDvrTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which('cc')
        if not compiler:
            raise unittest.SkipTest('Host C compiler required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        directory = Path(cls.work.name)
        library = directory / 'live-window.so'
        subprocess.run([compiler, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), str(ROOT / 'src/media/live_window.c'), str(ROOT / 'src/media/live_dvr.c'),
                        '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.lib.vt_live_clock_position.argtypes = [C.POINTER(Clock), C.POINTER(Window), C.c_uint64, C.c_int]
        cls.lib.vt_live_clock_position.restype = C.c_uint64
        cls.lib.vt_live_window_target.argtypes = [C.POINTER(Window), C.c_float]
        cls.lib.vt_live_window_target.restype = C.c_uint64
        cls.lib.vt_live_window_fraction.argtypes = [C.POINTER(Window), C.c_uint64]
        cls.lib.vt_live_window_fraction.restype = C.c_float
        cls.lib.vt_live_dvr_parse.argtypes = [C.c_char_p, C.c_char_p]
        cls.lib.vt_live_dvr_parse.restype = C.POINTER(Index)
        cls.lib.vt_live_dvr_free.argtypes = [C.POINTER(Index)]
        cls.lib.vt_live_dvr_url.argtypes = [C.POINTER(Index), C.c_uint64]
        cls.lib.vt_live_dvr_url.restype = C.c_void_p
        cls.lib.vt_live_dvr_playlist.argtypes = [C.POINTER(Index), C.c_size_t, C.c_size_t, C.c_int]
        cls.lib.vt_live_dvr_playlist.restype = C.c_void_p
        cls.lib.vt_live_dvr_append.argtypes = [C.POINTER(Index), C.c_char_p]
        cls.lib.vt_live_dvr_find.argtypes = [C.POINTER(Index), C.c_uint64]
        cls.lib.vt_live_dvr_find.restype = C.c_size_t
        cls.free = C.CDLL(None).free
        cls.free.argtypes = [C.c_void_p]
        cls.hls = directory / 'hls-dvr'
        subprocess.run([compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-pthread',
                        '-I' + str(ROOT / 'tests/stubs'), '-I' + str(ROOT / 'src'),
                        str(ROOT / 'tests/test_hls.c'), str(ROOT / 'src/media/hls.c'), str(ROOT / 'src/media/live_dvr.c'),
                        '-o', str(cls.hls)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_signed_segment_rewind_audio_alignment_reload_trim_and_jump_to_live(self):
        subprocess.run([str(self.hls)], check=True, timeout=90)

    def fixture(self, timeline=None, video=None, audio=None):
        if timeline is None:
            timeline = '<S t="0" d="3599"/><S d="5066" yt:sid="-117"/><S d="5000" r="77"/>'
        def urls(values):
            return ''.join(f'<SegmentURL media="sq/{i}/lmt/{v}"/>' for i, v in enumerate(values))
        versions = [1] * 2 + [30] * 30 + [32] * 48
        xml = ('<MPD><Period><SegmentList startNumber="0" timescale="1000" presentationTimeOffset="0">'
               f'<SegmentTimeline>{timeline}</SegmentTimeline></SegmentList><AdaptationSet>'
               f'<Representation id="135"><SegmentList>{urls(video or versions)}</SegmentList></Representation>'
               f'<Representation id="140"><SegmentList>{urls(audio or versions)}</SegmentList></Representation>'
               '</AdaptationSet></Period></MPD>')
        url = 'file://server.example/itag/94/sig/original/playlist/index.m3u8/sq/79/goap/lmt%3D32/govp/lmt%3D32/dur/5.000/file/seg.ts'
        return xml.encode(), url.encode()

    def take(self, pointer):
        self.assertTrue(pointer)
        text = C.string_at(pointer).decode()
        self.free(pointer)
        return text

    def test_remote_history_starts_at_broadcast_zero_and_uses_each_old_segment_version(self):
        index = self.lib.vt_live_dvr_parse(*self.fixture())
        self.assertTrue(index)
        try:
            self.assertEqual(index.contents.count, 80)
            self.assertEqual(index.contents.segments[0].start, 0)
            self.assertEqual(index.contents.segments[2].start, 8665000)
            url = self.take(self.lib.vt_live_dvr_url(index, 0))
            self.assertIn('/sig/original/', url)
            self.assertIn('/sq/0/goap/lmt%3D1/govp/lmt%3D1/dur/3.599/', url)
            self.assertEqual(self.lib.vt_live_dvr_find(index, 0), 0)
            self.assertEqual(self.lib.vt_live_dvr_find(index, 10000), 2)
            self.assertEqual(self.lib.vt_live_dvr_find(index, 2**64-1), 75)
            playlist = self.take(self.lib.vt_live_dvr_playlist(index, 0, 32, False))
            self.assertEqual(playlist.count('#EXTINF:'), 32)
            self.assertIn('#EXT-X-DISCONTINUITY\n', playlist)
            self.assertNotIn('#EXT-X-ENDLIST', playlist)
            self.assertFalse(self.lib.vt_live_dvr_playlist(index, 0, 33, False))
        finally:
            self.lib.vt_live_dvr_free(index)

    def test_new_live_entries_extend_only_the_right_edge_and_gaps_require_remote_refresh(self):
        index = self.lib.vt_live_dvr_parse(*self.fixture())
        self.assertTrue(index)
        try:
            def page(seq):
                return (f'#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:{seq}\n#EXTINF:5.0,\n'
                        f'https://server.example/itag/94/sq/{seq}/goap/lmt%3D33/govp/lmt%3D34/dur/5.000/file/seg.ts\n').encode()
            self.assertEqual(self.lib.vt_live_dvr_append(index, page(80)), 0)
            self.assertEqual(index.contents.count, 81)
            self.assertEqual(index.contents.segments[0].start, 0)
            self.assertEqual(index.contents.segments[80].audio_lmt, 33)
            self.assertEqual(index.contents.segments[80].video_lmt, 34)
            self.assertEqual(self.lib.vt_live_dvr_append(index, page(83)), -1)
            self.assertEqual(index.contents.count, 81)
        finally:
            self.lib.vt_live_dvr_free(index)

    def test_incomplete_unbounded_or_entity_bearing_remote_indexes_are_rejected(self):
        xml, url = self.fixture()
        broken = [xml.replace(b'r="77"', b'r="999999"'), xml.replace(b'd="3599"', b'd="0"'),
                  self.fixture(video=[1] * 79)[0], xml.replace(b'<MPD>', b'<!DOCTYPE MPD><MPD>'),
                  xml.replace(b'sq/5/lmt/', b'https://other.example/5/lmt/')]
        for body in broken:
            self.assertFalse(self.lib.vt_live_dvr_parse(body, url))

    def test_only_server_retention_limits_can_advance_the_earliest_dvr_position(self):
        xml, url = self.fixture()
        index = self.lib.vt_live_dvr_parse(xml.replace(b'<MPD>',
            b'<MPD yt:earliestMediaSequence="10" timeShiftBufferDepth="PT100.000S">'), url)
        self.assertTrue(index)
        try:
            self.assertEqual(index.contents.segments[0].sequence, 10)
            first = self.lib.vt_live_dvr_find(index, 0)
            self.assertGreater(index.contents.segments[first].sequence, 50)
            playlist = self.take(self.lib.vt_live_dvr_playlist(index, 0, 5, False))
            self.assertNotIn('/sq/0/', playlist)
            self.assertIn(f'/sq/{index.contents.segments[first].sequence}/', playlist)
        finally:
            self.lib.vt_live_dvr_free(index)

    def test_captured_server_dvr_index_includes_the_actual_opening_segment(self):
        capture = ROOT / 'build/tmp/live-dvr-0103'
        if not (capture / 'manifest.mpd').exists():
            self.skipTest('Optional current YouTube DVR capture unavailable')
        import re
        media = (capture / 'media.m3u8').read_text()
        url = next(line for line in media.splitlines() if line.startswith('https://'))
        index = self.lib.vt_live_dvr_parse((capture / 'manifest.mpd').read_bytes(), url.encode())
        self.assertTrue(index)
        try:
            self.assertGreater(index.contents.count, 1000)
            self.assertEqual(index.contents.segments[0].start, 0)
            urls = [self.take(self.lib.vt_live_dvr_url(index, number)) for number in [0, 500]]
            (capture / 'native-generated-urls.txt').write_text('\n'.join(urls))
            self.assertNotEqual(re.search('/goap/([^/]+)', urls[0]).group(1),
                                re.search('/goap/([^/]+)', url).group(1))
        finally:
            self.lib.vt_live_dvr_free(index)

    def test_decoder_timestamp_origin_and_window_trims_do_not_move_the_playhead(self):
        clock, window = Clock(), Window(0, 30000, 10000, 1)
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 0, False), 10000)
        self.assertFalse(clock.initialized)
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 9000000, True), 10000)
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 9003000, True), 13000)
        window.start, window.edge = 5000, 35000
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 9004000, True), 14000)

    def test_reopening_an_earlier_segment_resets_the_clock_without_a_fake_vod_seek(self):
        clock, window = Clock(), Window(0, 50000, 40000, 1)
        self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 9000000, True)
        window.session_start, window.generation = 10000, 2
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 8970000, True), 10000)
        self.assertEqual(self.lib.vt_live_clock_position(C.byref(clock), C.byref(window), 8971000, True), 11000)

    def test_slider_maps_to_the_same_retained_timeline_in_both_directions(self):
        window = Window(10000, 50000, 40000, 1)
        for fraction, target in [(0, 10000), (.25, 20000), (.5, 30000), (1, 50000)]:
            self.assertEqual(self.lib.vt_live_window_target(C.byref(window), fraction), target)
            self.assertAlmostEqual(self.lib.vt_live_window_fraction(C.byref(window), target), fraction)
        self.assertEqual(self.lib.vt_live_window_target(C.byref(window), -1), 10000)
        self.assertEqual(self.lib.vt_live_window_target(C.byref(window), 2), 50000)
        self.assertEqual(self.lib.vt_live_window_fraction(C.byref(window), 0), 0)
        self.assertEqual(self.lib.vt_live_window_fraction(C.byref(window), 999999), 1)
