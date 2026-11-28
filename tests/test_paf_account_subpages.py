"""Personal page sub-pages use PAF's native 3D push, like the system Settings pages."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding='utf8').replace('\r\n', '\n')


def body(source, signature):
    text = source[source.index(signature):]
    return text[:text.index('\n}\n')]


class AccountSubpageMotionTests(unittest.TestCase):
    def test_pages_sit_in_centred_full_screen_frames(self):
        layout = read('resource/vitube.xml')
        for template, frame, page in [('account_page_template', 'account_page_frame', 'account_page'),
                                      ('saved_library_template', 'saved_library_frame', 'saved_library')]:
            block = layout[layout.index('<template id="%s"' % template):]
            block = block[:block.index('</template>')]
            self.assertIn('<plane id="%s" style="_common_style_plane_transparent">\n'
                          '        <layout_hint size="960, 544" />' % frame, block)
            # The frame wraps the page, which keeps its offset beside the rail.
            self.assertLess(block.index('id="%s"' % frame), block.index('<plane id="%s"' % page))
            self.assertIn('<layout_hint size="856, 512" pos="52, -16" />', block)

    def test_native_3d_pair_in_both_directions(self):
        account = read('src/paf_ui/account_page.cpp')
        self.assertIn('constexpr auto subpage_in = common::transition::Type_3D_SlideFromFront;', account)
        self.assertIn('constexpr auto subpage_back = common::transition::Type_3D_SlideToBack1;', account)
        start = body(account, 'void start_subpage_push(')
        self.assertIn('front_time = front->Show(subpage_in);', start)
        self.assertIn('back_time = common::transition::Do(0, back, subpage_back, false, false);', start)
        # Back plays both in reverse instead of showing with an exit effect.
        self.assertIn('back->Show();\n        back_time = common::transition::DoReverse(0, back, subpage_back, false, false);', start)
        self.assertIn('front_time = front->Hide(subpage_in);', start)
        self.assertIn('vt_paf_log(trace);', start)

    def test_receded_page_hides_and_resets_at_the_end(self):
        account = read('src/paf_ui/account_page.cpp')
        finish = body(account, 'void finish_subpage_push() {')
        self.assertIn('if (push.forward) push.back->Hide(common::transition::Type_Reset);', finish)
        update = body(account, 'void update_account_page() {')
        self.assertIn('if (changed && !motion) account_page->Hide();', update)
        self.assertIn('if (!animate) saved_library->root->Hide();', account)
        self.assertIn('poll_subpage_push(sceKernelGetProcessTimeWide());', read('src/paf_ui/probe.cpp'))

    def test_library_and_history_push_both_ways(self):
        account = read('src/paf_ui/account_page.cpp')
        self.assertIn('if (pushed) start_subpage_push(library.root, account_page, true);', account)
        back = body(account, 'void back_from_saved_library() {')
        self.assertIn('start_subpage_push(saved_library->root, account_page, false);', back)
        probe = read('src/paf_ui/probe.cpp')
        nav = body(probe, 'void select_navigation(int destination, bool clear_history) {')
        self.assertTrue(nav.split('\n', 1)[1].lstrip().startswith('finish_subpage_push();'))
        self.assertIn('start_subpage_push(nullptr, account_page, destination == history_destination,', nav)

    def test_every_entry_and_exit_requests_the_motion(self):
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('if (logged_in) { account_subpage_motion = true; open_saved_library(SavedPage::Playlists); }', probe)
        self.assertEqual(probe.count('{ account_subpage_motion = true; select_navigation(account_destination); }'), 2)


if __name__ == '__main__':
    unittest.main()
