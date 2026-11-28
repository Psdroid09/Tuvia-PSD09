"""Feed thumbnails download on their own worker instead of the backend queue."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def frontend_source():
    """probe.cpp and the pages split out of it, as one text."""
    return '\n'.join(path.read_text(encoding='utf8') for path in sorted((ROOT / 'src/paf_ui').glob('*.cpp')))


class ImageFetchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc')
        if not cc:
            raise unittest.SkipTest('Host C compiler required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        cls.harness = Path(cls.work.name) / 'image-fetch'
        subprocess.run([cc, '-Wall', '-Wextra', '-Werror', '-pthread', '-fsanitize=address,undefined',
                        '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'external/vita-https/include'),
                        str(ROOT / 'src/paf_ui/image_fetch.c'), str(ROOT / 'tests/fixtures/image_fetch/harness.c'),
                        '-o', str(cls.harness)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_queue_dedup_cancel_and_shutdown(self):
        run = subprocess.run([str(self.harness)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn('image fetch scenarios passed', run.stdout)

    @staticmethod
    def function(source, name):
        start = source.index('\nvoid %s() {' % name)
        return source[start:source.index('\n}\n', start)]

    def test_probe_routes_images_to_the_worker(self):
        probe = frontend_source()
        thumbs = self.function(probe, 'pump_feed_thumbnails')
        guard = thumbs[:thumbs.index('static int thumb_group')]
        # The worker path no longer requires the backend to be idle.
        self.assertNotIn('job', guard)
        self.assertNotIn('has_queued', guard)
        self.assertIn('vt_image_submit(PB_THUMB', thumbs)
        # Changing feeds drops only queued thumbnails, never other kinds.
        self.assertIn('vt_image_clear_pending(PB_THUMB)', thumbs)
        self.assertNotIn('vt_image_clear_pending(-1)', probe)
        # The backend path survives only as the fallback when the worker failed to start.
        self.assertRegex(thumbs, r'if \(job \|\| has_queued\) break;\s*fetch\(PB_THUMB')
        workers = self.function(probe, 'pump_worker_images')
        self.assertIn('if (!image_worker', workers)
        for kind in ['PB_SEARCH_IMAGE', 'PB_CHANNEL_BANNER', 'PB_ACCOUNT_BANNER', 'PB_ACCOUNT_THUMB', 'PB_AVATAR']:
            self.assertIn('vt_image_submit(' + kind, probe)
            # Each kind is applied from the worker's results ...
            self.assertIn('case %s:' % kind, self.function(probe, 'poll_image_results'))
        # ... and the backend requests for them only remain as the fallback.
        for fallback in ['fetch(PB_SEARCH_IMAGE, row.banner_url', 'fetch(PB_CHANNEL_BANNER,', 'fetch(PB_ACCOUNT_BANNER,']:
            line = probe[probe.rindex('\n', 0, probe.index(fallback)) - 120:probe.index(fallback)]
            self.assertIn('!image_worker', line, fallback)
        self.assertRegex(probe, r'if \(!image_worker\) for \(size_t i = 0; i < view\.cards\.size\(\)')
        self.assertRegex(probe, r'else if \(!image_worker\) for \(int i = 0; i < account_history_count')
        # Validation that the backend applied before handing images over still runs.
        results = self.function(probe, 'poll_image_results')
        # Decoding happens on the UI thread: a burst of finished downloads is
        # spread over frames instead of stalling the frame that scrolls them in.
        self.assertIn('decoded < image_results_per_frame && vt_image_poll(&image)', results)
        self.assertNotIn('while (vt_image_poll', results)
        # While a list moves, decoding waits; a long scroll still lets images through.
        self.assertIn('if (list_in_motion(now))', results)
        self.assertLess(results.index('list_in_motion(now)'), results.index('vt_image_poll(&image)'))
        motion = self.function(probe.replace('void sample_list_motion(uint64_t now) {',
                                             'void sample_list_motion() {'), 'sample_list_motion')
        self.assertIn('sceCtrlPeekBufferPositive', motion)
        self.assertIn('mode != SCE_CTRL_MODE_DIGITAL', motion)
        self.assertRegex(probe, r'void tick\(void \*\) \{\s*(SlowStep tick_step\("tick"\);\s*)?\{\s*'
                                r'const uint64_t now = sceKernelGetProcessTimeWide\(\);'
                                r'\s*record_frame\(now\);\s*sample_list_motion\(now\);')
        header = (ROOT / 'src/paf_ui/probe_internal.h').read_text(encoding='utf8')
        self.assertRegex(header, r'constexpr int image_results_per_frame = [12];')
        # vt_paf_log writes the memory card synchronously: no log per decoded thumbnail.
        apply = self.function(probe.replace('void apply_thumb_result(const PbResult &result) {',
                                            'void apply_thumb_result() {'), 'apply_thumb_result')
        success = apply[apply.index('load_image_surface'):apply.index('thumbs[result.option] = tex;')]
        self.assertIn('if (!tex.get())', success)
        self.assertIn('yt_avatar_image_valid', results)
        self.assertIn('yt_image_valid', results)
        self.assertIn('vt_image_start()', probe)
        self.assertIn('vt_avatar_use_image_worker(image_worker)', probe)
        self.assertRegex(probe, r'vt_image_shutdown\(\);\s*pb_shutdown\(\);')
        self.assertIn('poll_image_results();', probe)
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf8')
        self.assertIn('src/paf_ui/image_fetch.c', cmake)


if __name__ == '__main__':
    unittest.main()
