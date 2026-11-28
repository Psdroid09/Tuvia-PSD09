"""Shorts pause feedback and the video plane while nothing is decoded."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "paf_ui/pop_fade.h"
#include <stdio.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    VtPopFade f;
    CHECK(vt_pop_fade(0, &f) && f.alpha == 0.0f && f.scale > 0.55f && f.scale < 0.65f);
    /* Grows and brightens without going backwards. */
    float scale = 0, alpha = -1;
    for (int ms = 0; ms < VT_POP_IN_MS; ms += 10) {
        CHECK(vt_pop_fade((float)ms, &f));
        CHECK(f.scale >= scale && f.alpha >= alpha);
        scale = f.scale; alpha = f.alpha;
    }
    CHECK(vt_pop_fade(300, &f) && f.scale == 1.0f && f.alpha == 1.0f);
    /* Fades out while swelling a little, then is over. */
    alpha = 2;
    for (int ms = VT_POP_HOLD_MS; ms < VT_POP_END_MS; ms += 10) {
        CHECK(vt_pop_fade((float)ms, &f));
        CHECK(f.alpha <= alpha && f.scale >= 1.0f && f.scale <= 1.16f);
        alpha = f.alpha;
    }
    CHECK(alpha < 0.05f);
    CHECK(!vt_pop_fade(VT_POP_END_MS, &f));
    CHECK(!vt_pop_fade(-1, &f));
    CHECK(!vt_pop_fade(10, 0));
    puts("pop fade ok");
    return 0;
}
'''


def frontend_source():
    return '\n'.join(p.read_text(encoding='utf8') for p in sorted((ROOT / 'src/paf_ui').glob('*.cpp')))


class ShortsFeedbackTests(unittest.TestCase):
    def test_pop_fade_curve(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('A host C compiler is required')
        scratch = ROOT / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            harness = Path(directory) / 'harness.c'
            harness.write_text(HARNESS, encoding='utf8')
            executable = Path(directory) / 'pop-fade-test'
            subprocess.run([compiler, '-std=c99', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                            str(ROOT / 'src/paf_ui/pop_fade.c'), str(harness), '-o', str(executable)], check=True)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_pausing_or_resuming_a_short_flashes_its_icon(self):
        source = frontend_source()
        layout = (ROOT / 'resource/vitube.xml').read_text(encoding='utf8')
        for name in ['pause', 'play']:
            self.assertIn('<texture id="icon_shorts_%s" src="texture/shorts_%s.png"' % (name, name), layout)
            self.assertTrue((ROOT / ('resource/texture/shorts_%s.png' % name)).is_file())
            self.assertIn('"icon_shorts_%s"' % name, source)
        # Under the tap target, so taps during the animation still reach it.
        video = layout[layout.index('<plane id="shorts_video"'):layout.index('id="video_busy"')]
        self.assertLess(video.index('id="shorts_state_icon"'), video.index('id="shorts_tap"'))
        # A Shorts tap waits out the double-tap window; the tick then pauses
        # or resumes and flashes the matching icon.
        self.assertIn('else if (shorts_visible && !watch) tap_short(sceKernelGetProcessTimeWide());', source)
        resolve = source[source.index('void resolve_short_tap('):]
        resolve = resolve[:resolve.index('\n}\n')]
        self.assertIn('if (!shorts_tap_at || now - shorts_tap_at < SHORTS_DOUBLE_TAP_US) return;', resolve)
        self.assertRegex(resolve, r'pb_pause\(!status\.paused\);\s*flash_short_state_icon\(!status\.paused\);')
        self.assertIn('strcmp(shorts_tap_video, selected_video.video_id)', resolve)
        self.assertIn('resolve_short_tap(sceKernelGetProcessTimeWide());', source)
        self.assertIn('animate_short_state_icon(sceKernelGetProcessTimeWide());', source)
        # Hidden from the start: the plane exists in the home scene.
        start = source[source.index('home = open_page("main");'):]
        self.assertIn('hide_short_state_icon();', start[:400])
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf8')
        self.assertIn('src/paf_ui/pop_fade.c', cmake)

    def test_double_tapping_a_short_likes_it(self):
        source = frontend_source()
        layout = (ROOT / 'resource/vitube.xml').read_text(encoding='utf8')
        self.assertIn('<texture id="icon_like_selected" src="texture/like_selected.png"', layout)
        tap = source[source.index('void tap_short('):]
        tap = tap[:tap.index('\n}\n')]
        self.assertIn('now - shorts_tap_at < SHORTS_DOUBLE_TAP_US', tap)
        self.assertIn('shorts_tap_at = 0;\n        like_short();', tap)
        like = source[source.index('static void like_short('):]
        like = like[:like.index('\n}\n')]
        # Signed out goes through the usual sign-in prompt; an existing like is
        # kept rather than toggled off, and the like icon still flashes.
        self.assertIn('if (!logged_in) { rate_video(YT_RATING_LIKE); return; }', like)
        self.assertIn('if (!(video_actions.rating_known && video_actions.rating == YT_RATING_LIKE)) '
                      'rate_video(YT_RATING_LIKE);', like)
        self.assertIn('flash_short_icon("icon_like_selected");', like)

    def test_video_plane_hidden_without_a_frame(self):
        source = frontend_source()
        # The plane's style is white: every texture change goes through the
        # helper that hides it when there is no texture.
        self.assertNotRegex(source, r'FindChild\("video_frame"\)->SetTexture')
        self.assertNotIn('plane->SetTexture(copy);', source)
        helper = source[source.index('void show_video_texture('):]
        helper = helper[:helper.index('\n}\n')]
        self.assertIn('if (texture.get()) plane->Show();', helper)
        self.assertIn('else plane->Hide();', helper)
        for page in ['home = open_page("main");', 'watch = open_page("watch", true);']:
            after = source[source.index(page):]
            self.assertIn('show_video_texture(', after[:400], page)


if __name__ == '__main__':
    unittest.main()
