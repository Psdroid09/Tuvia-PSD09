"""Watch swipe paths, release continuity, edge limits and tab-button easing."""
import ctypes as C
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Swipe(C.Structure):
    _fields_ = [(n, C.c_int) for n in ('tracking', 'blocked', 'dragging', 'pointer', 'category')] + [
        (n, C.c_float) for n in ('start_x', 'start_y', 'last_x', 'last_y', 'offset', 'velocity')
    ] + [('last_us', C.c_uint64)]


class Motion(C.Structure):
    _fields_ = [(n, C.c_float) for n in ('start', 'to', 'offset')] + [
        ('started_us', C.c_uint64)
    ] + [(n, C.c_int) for n in ('duration_us', 'active', 'smooth')]


class Pager(C.Structure):
    _fields_ = [('swipe', Swipe), ('motion', Motion), ('position', C.c_float),
                ('page', C.c_int), ('target', C.c_int), ('click_until', C.c_uint64)]


class WatchPagerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc')
        if not cc:
            raise unittest.SkipTest('Host C compiler required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        library = Path(cls.work.name) / 'watch_pager.so'
        subprocess.run([cc, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), str(ROOT / 'src/paf_ui/home_swipe.c'),
                        str(ROOT / 'src/paf_ui/watch_pager.c'), '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.lib.vt_watch_pager_reset.argtypes = [C.POINTER(Pager), C.c_int]
        cls.lib.vt_watch_pager_select.argtypes = [C.POINTER(Pager), C.c_int, C.c_uint64]
        cls.lib.vt_watch_pager_touch.argtypes = [C.POINTER(Pager)] + [C.c_int] * 3 + [
            C.c_float, C.c_float, C.c_uint64]
        cls.lib.vt_watch_pager_tick.argtypes = [C.POINTER(Pager), C.c_uint64]
        cls.lib.vt_watch_pager_tick.restype = C.c_float

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setUp(self):
        self.p = Pager()

    def reset(self, page=0):
        self.lib.vt_watch_pager_reset(C.byref(self.p), page)

    def touch(self, x, y=200, ms=0, count=1, pressed=False, pointer=0):
        return self.lib.vt_watch_pager_touch(C.byref(self.p), count, pointer, pressed,
                                            x, y, 1000000 + ms * 1000)

    def tick(self, ms):
        return self.lib.vt_watch_pager_tick(C.byref(self.p), 1000000 + ms * 1000)

    def test_both_pages_follow_each_sample_and_reverse_before_release(self):
        for page, start, samples in [(0, 850, [820, 700, 780]), (1, 650, [680, 820, 720])]:
            self.reset(page)
            self.touch(start, pressed=True)
            for i, x in enumerate(samples):
                self.touch(x, ms=100 * (i + 1))
                self.assertAlmostEqual(self.p.position, page - (x - start) / 384, places=5)
                self.assertEqual(self.p.page, page)
                self.assertFalse(self.p.motion.active)

    def test_release_keeps_last_position_and_finishes_at_correct_page(self):
        for page, start, end, target in [(0, 850, 640, 1), (1, 650, 860, 0)]:
            self.reset(page)
            self.touch(start, pressed=True)
            self.touch(end, ms=180)
            before = self.p.position
            self.touch(end, ms=200, count=0)
            self.assertEqual(self.p.target, target)
            self.assertAlmostEqual(self.tick(200), before)
            self.assertAlmostEqual(self.tick(460), target)
            self.assertEqual(self.p.page, target)
            self.assertFalse(self.p.motion.active)

    def test_tab_grab_tracks_the_finger_and_keeps_its_mode_outside_the_header(self):
        for page, start, dx in [(0, 670, 80), (1, 860, -80)]:
            self.reset(page)
            self.touch(start, y=64, pressed=True)
            self.touch(start + dx, y=105, ms=160)
            self.assertAlmostEqual(self.p.position, page + dx / 192, places=6)
            self.touch(start + dx / 2, y=105, ms=270)
            self.assertAlmostEqual(self.p.position, page + dx / 384, places=6)
            self.touch(start + dx, y=105, ms=460)
            before = self.p.position
            self.touch(start + dx, y=105, ms=550, count=0)
            self.assertAlmostEqual(self.tick(550), before)
            self.assertEqual(self.tick(810), 1 - page)

    def test_tab_tap_and_release_only_flick_are_distinct(self):
        self.touch(670, y=64, pressed=True)
        self.assertFalse(self.touch(671, y=64, ms=100, count=0))
        self.assertFalse(self.p.motion.active)
        self.touch(670, y=64, ms=200, pressed=True)
        self.assertTrue(self.touch(730, y=64, ms=230, count=0))
        self.assertEqual(self.tick(490), 1)

    def test_tab_grab_clamps_at_both_outside_edges(self):
        for page, start, dx in [(0, 670, -60), (1, 860, 60)]:
            self.reset(page)
            self.touch(start, y=64, pressed=True)
            self.touch(start + dx, y=64, ms=100)
            self.assertEqual(self.p.position, page)
            self.touch(start + dx, y=64, ms=150, count=0)
            self.assertEqual(self.tick(410), page)

    def test_short_drag_cancels_and_flick_commits(self):
        for release_ms, expected in [(600, 0), (50, 1)]:
            self.reset()
            self.touch(850, pressed=True)
            self.touch(810, ms=release_ms - 10)
            self.touch(800, ms=release_ms, count=0)
            self.assertEqual(self.p.target, expected)

    def test_outer_edges_do_not_reveal_a_third_page(self):
        for page, start, end in [(0, 650, 850), (1, 850, 650)]:
            self.reset(page)
            self.touch(start, pressed=True)
            self.touch(end, ms=100)
            self.assertEqual(self.p.position, page)
            self.touch(end, ms=120, count=0)
            self.assertEqual(self.p.target, page)

    def test_vertical_scroll_player_infobar_and_unpressed_contacts_are_ignored(self):
        for x, y, pressed in [(400, 200, True), (700, 10, True), (700, 200, False)]:
            self.reset()
            self.touch(x, y, pressed=pressed)
            self.touch(x - 100, y, ms=100)
            self.assertEqual(self.p.position, 0)
            self.assertFalse(self.p.swipe.tracking)
        self.reset()
        self.touch(850, pressed=True)
        self.touch(845, y=240, ms=50)
        self.touch(650, y=250, ms=100)
        self.assertEqual(self.p.position, 0)
        self.assertFalse(self.p.swipe.dragging)

    def test_multitouch_and_pointer_changes_return_to_current_page(self):
        for extra in [dict(count=2), dict(pointer=1)]:
            self.reset()
            self.touch(850, pressed=True)
            self.touch(700, ms=100)
            self.touch(650, ms=150, **extra)
            self.assertEqual(self.p.target, 0)
            self.assertEqual(self.tick(410), 0)

    def test_tab_buttons_use_directional_nonlinear_motion_without_a_load_barrier(self):
        for page in [0, 1]:
            self.reset(page)
            target = 1 - page
            self.lib.vt_watch_pager_select(C.byref(self.p), target, 1000000)
            self.assertEqual(self.tick(0), page)
            early = self.tick(26)
            self.assertLess(abs(early - page), .1)
            self.assertAlmostEqual(self.tick(130), .5)
            self.assertEqual(self.tick(260), target)
            self.assertEqual(self.p.page, target)

    def test_reset_while_moving_restores_input_and_selected_endpoint(self):
        self.lib.vt_watch_pager_select(C.byref(self.p), 1, 1000000)
        self.tick(130)
        self.reset(0)
        self.assertEqual(self.p.position, 0)
        self.assertFalse(self.p.motion.active)
        self.assertFalse(self.p.swipe.tracking)
        self.assertEqual(self.p.click_until, 0)


if __name__ == '__main__':
    unittest.main()
