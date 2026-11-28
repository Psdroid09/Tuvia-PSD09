"""Refresh gestures, broadcast UI clocks and shared browse metadata."""
import ctypes as C
import ctypes.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


def frontend_source():
    """probe.cpp and the pages split out of it, as one text."""
    return '\n'.join(path.read_text(encoding='utf8') for path in sorted((ROOT / 'src/paf_ui').glob('*.cpp')))


class Pull(C.Structure):
    _fields_ = [(key, C.c_int) for key in ['tracking', 'blocked', 'pointer', 'armed']] + [
        (key, C.c_float) for key in ['start_x', 'start_y', 'last_x', 'last_y', 'distance',
                                   'offset', 'settle_from', 'settle_to']] + [
        ('settle_started', C.c_uint64), ('settling', C.c_int), ('refreshing', C.c_int)]


class Badge(C.Structure):
    _fields_ = [('sampled', C.c_uint64), ('position', C.c_uint64), ('delay', C.c_double),
                ('gray', C.c_float), ('initialized', C.c_int), ('behind', C.c_int)]


class BrowseFeatureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler, jansson = shutil.which('cc'), ctypes.util.find_library('jansson')
        if not compiler or not jansson:
            raise unittest.SkipTest('Host C compiler and Jansson required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        cls.directory = Path(cls.work.name)
        library = cls.directory / 'browse.so'
        subprocess.run([compiler, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), str(ROOT / 'src/paf_ui/pull_refresh.c'),
                        str(ROOT / 'src/paf_ui/live_badge.c'), '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.lib.vt_pull_refresh_touch.argtypes = [C.POINTER(Pull), C.c_int, C.c_int, C.c_int, C.c_int,
                                                C.c_float, C.c_float, C.c_int, C.c_uint64]
        cls.lib.vt_pull_refresh_update.argtypes = [C.POINTER(Pull), C.c_uint64]
        cls.lib.vt_pull_refresh_update.restype = C.c_float
        cls.lib.vt_pull_refresh_finish.argtypes = [C.POINTER(Pull), C.c_uint64]
        cls.lib.vt_live_badge_update.argtypes = [C.POINTER(Badge), C.c_uint64, C.c_uint64,
                                               C.c_int, C.POINTER(C.c_ubyte)]
        cls.parser = cls.directory / 'browse-parser'
        subprocess.run([compiler, '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                        '-I' + str(ROOT / 'external/jansson'),
                        str(ROOT / 'tests/fixtures/browse_features.c'),
                        str(ROOT / 'src/yt/parse.c'), str(ROOT / 'src/yt/avatar.c'),
                        '-l:' + jansson, '-o', str(cls.parser)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def touch(self, state, x, y, contacts=1, pressed=False, top=True, pointer=0, released=None, now=None):
        self.touch_us = now if now is not None else getattr(self, 'touch_us', 1000000) + 16667
        if released is None:
            released = contacts == 0
        return self.lib.vt_pull_refresh_touch(C.byref(state), contacts, pointer, pressed, released,
                                               x, y, top, self.touch_us)

    def test_shared_parser_filters_ads_identifies_shorts_and_broadcasts_and_full_post_image(self):
        subprocess.run([str(self.parser)], check=True, timeout=10)

    def test_refresh_only_fires_once_after_armed_release(self):
        state = Pull()
        self.assertEqual(self.touch(state, 350, 150, pressed=True), 0)
        self.assertEqual(self.touch(state, 352, 233), 0)
        self.assertFalse(state.armed)
        self.assertEqual(self.touch(state, 352, 300), 0)
        self.assertTrue(state.armed)
        self.assertEqual(self.touch(state, 352, 300, contacts=0), 1)
        self.assertEqual(self.touch(state, 352, 300, contacts=0), 0)

    def test_mid_list_press_cannot_become_a_refresh_when_scroll_reaches_top(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True, top=False)
        self.touch(state, 350, 300, top=True)
        self.assertEqual(self.touch(state, 350, 300, contacts=0), 0)

    def test_upward_sideways_multitouch_and_pointer_changes_cancel(self):
        cases = [(350, 100, 1, 0), (480, 160, 1, 0), (350, 260, 2, 0), (350, 260, 1, 1)]
        for x, y, contacts, pointer in cases:
            with self.subTest(case=(x, y, contacts, pointer)):
                state = Pull()
                self.touch(state, 350, 150, pressed=True)
                self.touch(state, x, y, contacts=contacts, pointer=pointer)
                self.touch(state, 350, 340)
                self.assertEqual(self.touch(state, 350, 340, contacts=0), 0)

    def test_reversing_below_threshold_cancels_refresh(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        self.touch(state, 350, 300)
        self.assertTrue(state.armed)
        self.touch(state, 350, 180)
        self.assertEqual(self.touch(state, 350, 180, contacts=0), 0)

    def test_throbber_follows_each_sample_before_the_refresh_threshold(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        offsets = []
        for y in [175, 200, 235, 270]:
            self.assertEqual(self.touch(state, 350, y), 0)
            self.assertFalse(state.armed)
            offsets.append(state.offset)
        self.assertEqual(offsets, sorted(offsets))
        self.assertGreater(offsets[0], 0)
        self.assertLess(offsets[-1], 64)
        self.touch(state, 350, 200)
        self.assertLess(state.offset, offsets[-1])

    def test_short_pull_retracts_smoothly_without_starting_a_request(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        self.touch(state, 350, 235)
        before = state.offset
        self.assertEqual(self.touch(state, 350, 235, contacts=0), 0)
        released = self.touch_us
        self.assertAlmostEqual(state.offset, before)
        middle = self.lib.vt_pull_refresh_update(C.byref(state), released + 110000)
        self.assertGreater(middle, 0)
        self.assertLess(middle, before)
        self.assertEqual(self.lib.vt_pull_refresh_update(C.byref(state), released + 220000), 0)

    def test_long_pull_waits_for_explicit_release_then_pins_until_load_finishes(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        self.touch(state, 350, 310)
        self.assertTrue(state.armed)
        for _ in range(60):
            self.assertEqual(self.touch(state, 350, 310), 0)
            self.assertFalse(state.refreshing)
        self.assertEqual(self.touch(state, 350, 310, contacts=0), 1)
        released = self.touch_us
        self.assertEqual(self.lib.vt_pull_refresh_update(C.byref(state), released + 300000), 64)
        self.assertEqual(self.lib.vt_pull_refresh_update(C.byref(state), released + 5000000), 64)
        self.lib.vt_pull_refresh_finish(C.byref(state), released + 5000000)
        self.assertEqual(self.lib.vt_pull_refresh_update(C.byref(state), released + 5220000), 0)

    def test_missing_touch_sample_is_not_permission_to_refresh(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        self.touch(state, 350, 310)
        self.assertTrue(state.armed)
        self.assertEqual(self.touch(state, 350, 310, contacts=0, released=False), 0)
        self.assertFalse(state.refreshing)

    def test_final_release_below_threshold_retracts_even_without_another_move(self):
        state = Pull()
        self.touch(state, 350, 150, pressed=True)
        self.touch(state, 350, 310)
        self.assertTrue(state.armed)
        self.assertEqual(self.touch(state, 350, 200, contacts=0), 0)
        self.assertFalse(state.refreshing)

    def test_native_broadcast_control_opacity_and_visible_progress_bar(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('Host C++ compiler required')
        source = frontend_source()
        paint = re.search(r'void paint_broadcast_alpha\(.*?\n\}', source, re.S)
        controls = re.search(r'void update_broadcast_controls\(.*?\n\}', source, re.S)
        seek = re.search(r'void seek_event\(int32_t type,.*?\n\}', source, re.S)
        self.assertIsNotNone(paint)
        self.assertIsNotNone(controls)
        self.assertIsNotNone(seek)
        fixture = (ROOT / 'tests/fixtures/broadcast_controls.cpp').read_text(encoding='utf8')
        harness = self.directory / 'broadcast-controls.cpp'
        harness.write_text(fixture.replace('// PRODUCTION_PAINT', paint.group()).replace(
            '// PRODUCTION_CONTROLS', controls.group()).replace('// PRODUCTION_SEEK', seek.group()), encoding='utf8')
        executable = self.directory / 'broadcast-controls'
        subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), str(harness),
                        str(ROOT / 'src/paf_ui/live_badge.c'), str(ROOT / 'src/media/live_window.c'),
                        '-o', str(executable)], check=True)
        subprocess.run([str(executable)], check=True, timeout=10)

    def update(self, state, now, position, ready=True):
        alpha = (C.c_ubyte * 3)()
        self.lib.vt_live_badge_update(C.byref(state), now, position, ready, alpha)
        self.assertLessEqual(abs(sum(alpha) - 255), 1)
        return list(alpha)

    def test_live_badge_alternates_without_abrupt_texture_switch(self):
        state = Badge()
        first = self.update(state, 2000000, 0)
        middle = self.update(state, 2500000, 500)
        second = self.update(state, 3000000, 1000)
        self.assertEqual(first, [255, 0, 0])
        self.assertTrue(120 <= middle[0] <= 135 and 120 <= middle[1] <= 135)
        self.assertEqual(second, [0, 255, 0])
        self.assertFalse(state.behind)

    def test_pause_and_stall_turn_gray_and_reopen_resets_the_live_edge(self):
        state = Badge()
        self.update(state, 1000000, 0)
        for step in range(1, 601):
            alpha = self.update(state, 1000000 + step * 16667, 0)
        self.assertTrue(state.behind)
        self.assertGreater(alpha[2], 250)
        self.lib.vt_live_badge_reset(C.byref(state))
        self.assertEqual(self.update(state, 20000000, 0), [255, 0, 0])
        self.assertFalse(state.behind)

    def test_initial_buffering_does_not_create_fake_live_delay(self):
        state = Badge()
        for second in range(1, 30):
            self.update(state, second * 1000000, 0, ready=False)
        self.update(state, 30000000, 0)
        self.assertFalse(state.behind)
        self.assertEqual(state.delay, 0)

    def test_gray_badge_fades_back_after_successful_jump_to_live(self):
        state = Badge()
        state.gray, state.delay, state.behind = 1, 20000, 1
        self.lib.vt_live_badge_rejoin(C.byref(state))
        self.assertEqual(self.update(state, 2000000, 0), [0, 0, 255])
        alpha = self.update(state, 2050000, 50)
        self.assertFalse(state.behind)
        self.assertGreater(alpha[2], 0)
        self.assertLess(alpha[2], 255)
        self.assertGreater(alpha[0] + alpha[1], 0)
        for step in range(2, 100):
            alpha = self.update(state, 2000000 + step * 50000, step * 50)
        self.assertEqual(alpha[2], 0)

    def test_broadcast_assets_and_native_post_viewer_are_packaged(self):
        resource = ET.parse(ROOT / 'resource/vitube.xml')
        for prefix in ['live', 'premiere']:
            for index in range(4):
                texture = resource.find(".//texture[@id='icon_" + prefix + str(index) + "']")
                self.assertIsNotNone(texture)
                self.assertTrue((ROOT / 'resource' / texture.get('src')).is_file())
        viewer = resource.find(".//page[@id='post_image_viewer']")
        self.assertIsNotNone(viewer.find(".//corner_button[@id='post_image_back']"))
        self.assertIsNotNone(viewer.find(".//busyindicator[@id='post_image_busy']"))

    def test_refresh_indicator_is_clipped_above_the_page_until_pulled_out(self):
        resource = ET.parse(ROOT / 'resource/vitube.xml')
        canvas = resource.find(".//plane[@id='pull_refresh_canvas']")
        viewport = canvas.find("list_view[@id='pull_refresh_viewport']")
        content = canvas.find("plane[@id='pull_refresh_content']")
        self.assertIsNotNone(viewport)
        self.assertEqual(viewport.find('layout_hint').get('size'), content.find('layout_hint').get('size'))
        spinner = content.find("busyindicator[@id='pull_refresh_busy']")
        height = float(spinner.find('layout_hint').get('size').split(',')[1])
        center = float(spinner.find('layout_hint').get('pos').split(',')[1])
        boundary = float(content.find('layout_hint').get('size').split(',')[1]) / 2
        self.assertGreaterEqual(center - height / 2, boundary)


if __name__ == '__main__':
    unittest.main()
