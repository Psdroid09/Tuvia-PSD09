"""The Shorts comment sheet: slide-up motion, drag to dismiss, and its layout."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "paf_ui/comment_sheet.h"
#include <stdio.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define MS 1000ull
int main(void) {
    VtCommentSheet s;
    vt_sheet_reset(&s);
    CHECK(vt_sheet_closed(&s) && s.progress == 0);

    /* Opening slides up without overshooting and settles fully open. */
    vt_sheet_animate(&s, 1, 0);
    float last = 0;
    for (unsigned long long t = 0; t < VT_SHEET_FULL_US; t += 10 * MS) {
        float p = vt_sheet_update(&s, t);
        CHECK(p >= last && p <= 1);
        last = p;
    }
    CHECK(vt_sheet_update(&s, VT_SHEET_FULL_US) == 1 && !s.animating && !vt_sheet_closed(&s));

    /* A short drag down and release springs back open. */
    vt_sheet_drag_begin(&s, 300, 1000 * MS);
    vt_sheet_drag_move(&s, 340, 685, 1100 * MS);
    CHECK(s.progress < 1 && s.progress > 0.9f);
    CHECK(!vt_sheet_drag_end(&s, 1200 * MS));
    vt_sheet_update(&s, 5000 * MS);
    CHECK(s.progress == 1);

    /* Dragging past 30% of the height closes it. */
    vt_sheet_drag_begin(&s, 300, 6000 * MS);
    vt_sheet_drag_move(&s, 300 + 685 * 0.4f, 685, 7000 * MS);
    CHECK(vt_sheet_drag_end(&s, 7100 * MS));
    vt_sheet_update(&s, 9000 * MS);
    CHECK(vt_sheet_closed(&s));

    /* A quick downward flick closes it even after a short drag. */
    vt_sheet_animate(&s, 1, 10000 * MS); vt_sheet_update(&s, 11000 * MS);
    vt_sheet_drag_begin(&s, 300, 12000 * MS);
    vt_sheet_drag_move(&s, 330, 685, 12020 * MS);
    vt_sheet_drag_move(&s, 360, 685, 12040 * MS);
    CHECK(s.velocity >= 0.5f);
    CHECK(vt_sheet_drag_end(&s, 12050 * MS));

    /* It never moves above fully open or below closed. */
    vt_sheet_reset(&s); s.progress = 1;
    vt_sheet_drag_begin(&s, 300, 0);
    vt_sheet_drag_move(&s, 100, 685, 10 * MS);
    CHECK(s.progress == 1);
    vt_sheet_drag_move(&s, 2000, 685, 20 * MS);
    CHECK(s.progress == 0);
    puts("comment sheet ok");
    return 0;
}
'''


def read(path):
    return (ROOT / path).read_text(encoding='utf8').replace('\r\n', '\n')


class CommentSheetTests(unittest.TestCase):
    def test_sheet_motion(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('A host C compiler is required')
        scratch = ROOT / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            harness = Path(directory) / 'harness.c'
            harness.write_text(HARNESS, encoding='utf8')
            executable = Path(directory) / 'comment-sheet-test'
            subprocess.run([compiler, '-std=c99', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                            str(ROOT / 'src/paf_ui/comment_sheet.c'), str(harness), '-o', str(executable)], check=True)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_comment_button_slides_the_sheet(self):
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('if (comments) close_comment_sheet();', probe)
        self.assertIn('update_comment_panel();\n            open_comment_sheet();', probe)
        self.assertIn('poll_comment_sheet(sceKernelGetProcessTimeWide());', probe)
        self.assertIn('src/paf_ui/comment_sheet.c', read('CMakeLists.txt'))

    def test_portrait_sheet_is_full_width_under_the_video(self):
        shorts = read('src/paf_ui/shorts_page.cpp')
        self.assertIn('constexpr float sheet_portrait_top = 275;', shorts)
        self.assertIn('return shorts_portrait ? VT_SHORTS_PORTRAIT_HEIGHT - comment_sheet.progress * sheet_portrait_height', shorts)
        self.assertIn('const float width = portrait ? VT_SHORTS_PORTRAIT_WIDTH : 344;', shorts)
        watch = read('src/paf_ui/watch_page.cpp')
        self.assertIn('return shorts_visible ? (shorts_portrait ? VT_SHORTS_PORTRAIT_WIDTH : 344) : 366;', watch)
        self.assertNotIn('shorts_visible?344:366', watch)
        # The playing frame fits the space above the sheet.
        self.assertIn('const float height = shorts_visible ? short_video_height() : fullscreen ? 544 : 324;',
                      read('src/paf_ui/probe.cpp'))

    def test_drag_down_dismisses_from_the_top(self):
        shorts = read('src/paf_ui/shorts_page.cpp')
        poll = shorts[shorts.index('void poll_comment_sheet('):]
        poll = poll[:poll.index('\n}\n')]
        self.assertIn('y - sheet_top() < sheet_grab_strip ||', poll)
        self.assertIn('list_at_top(', poll)
        self.assertIn('list->SetActivate(false);', poll)
        self.assertIn('vt_sheet_drag_end(&comment_sheet, now);', poll)
        # Closing hides the panel the usual way once the slide finishes.
        self.assertIn('comments = false;\n            update_comment_panel();', poll)
        # Short swipes do not start on the sheet.
        self.assertIn('if (!shorts_swipe.tracking && comment_sheet_blocks(x, y)) pressed=false;', shorts)

    def test_rows_are_clipped_to_the_sheet(self):
        layout = read('resource/vitube.xml')
        side = layout[layout.index('<list_view id="comments_viewport"'):]
        # The viewport comes first, then the clip plane that holds the panel.
        self.assertLess(side.index('<plane id="comments_clip"'), side.index('<plane id="comments_panel"'))
        shorts = read('src/paf_ui/shorts_page.cpp')
        self.assertIn('viewport->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);', shorts)
        self.assertIn('viewport->SetSegmentHeader(0,home->FindChild("comments_clip"),false,false);', shorts)
        self.assertIn('viewport->SetActivate(false); viewport->Hide();', shorts)
        self.assertIn('home->FindChild("comments_panel")->SetPos(0, -hidden, 0);', shorts)
        # Hidden whenever comments are closed so it never takes taps meant for the video.
        watch = read('src/paf_ui/watch_page.cpp')
        self.assertIn('viewport->SetActivate(open);\n        if (open) viewport->Show(); else viewport->Hide();', watch)

    def test_portrait_rows_scroll_under_the_video(self):
        # The list does not clip on the device: in portrait the sheet sits
        # behind the video plane, which covers rows scrolled above it.
        shorts = read('src/paf_ui/shorts_page.cpp')
        layout = shorts[shorts.index('void layout_comment_sheet('):]
        layout = layout[:layout.index('\n}\n')]
        self.assertIn('viewport->SetParent(page, nullptr, 0);\n        viewport->SetBehind(video);', layout)
        self.assertIn('else viewport->SetParent(home->FindChild("shorts_side"), nullptr, 0);', layout)
        draw = shorts[shorts.index('void draw_comment_sheet('):]
        draw = draw[:draw.index('\n}\n')]
        # Controls drawn above the sheet fade out and stop taking taps.
        self.assertIn('const float shown = shorts_portrait ? 1 - comment_sheet.progress : 1;', draw)
        self.assertIn('home->FindChild(id)->SetActivate(!covered);', draw)
        self.assertIn('if (!covered) show_short_details();', draw)

    def test_rotation_closes_and_rebuilds_rows(self):
        shorts = read('src/paf_ui/shorts_page.cpp')
        rotate = shorts[shorts.index('void set_shorts_portrait('):]
        rotate = rotate[:rotate.index('\n}\n')]
        self.assertIn('reset_short_comments();', rotate)
        self.assertIn('vt_sheet_reset(&comment_sheet);', rotate)


if __name__ == '__main__':
    unittest.main()
