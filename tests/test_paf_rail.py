"""The left rail: its divider, and the two corner buttons on it."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def layout():
    return (ROOT / 'resource/vitube.xml').read_text(encoding='utf8')


def hint(xml, widget):
    block = xml[xml.index('id="%s"' % widget):]
    size, pos = re.search(r'<layout_hint size="([^"]+)" pos="([^"]+)"', block).groups()
    return [float(v) for v in size.split(',')], [float(v) for v in pos.split(',')]


def span(size, pos):
    """Screen columns [left, right) of a widget centred at pos on the 960 px screen."""
    left = 480 + pos[0] - size[0] / 2
    return left, left + size[0]


class RailTests(unittest.TestCase):
    def test_divider_is_not_covered_by_the_pages_beside_the_rail(self):
        xml = layout()
        rail = span(*hint(xml, 'rail'))
        divider = span(*hint(xml, 'rail_divider'))
        self.assertEqual(rail, (0, 104))
        # Inside the rail, on its last column.
        self.assertEqual(divider, (103, 104))
        # The headers and the Shorts page start at x=104 and would cover it.
        for widget in ['home_header', 'shorts_root']:
            self.assertGreaterEqual(span(*hint(xml, widget))[0], divider[1], widget)

    def test_custom_corner_styles_use_a_corner_sound_set(self):
        # A corner button plays a sound_corner_button set's decide sound; a plain
        # sound such as _common_sound_button_enter left search and more silent
        # (01.67-01.69). The firmware's own corner styles use these two sets.
        import hashlib
        def id_hash(name):
            return int.from_bytes(hashlib.sha1(name.encode()).digest()[:4], 'big')
        self.assertEqual(id_hash('_common_sound_corner_button_back'), 0x7d112423)
        self.assertEqual(id_hash('_common_sound_corner_button_menu'), 0x6b56caf8)
        styles = re.findall(r'<style_corner_button [^>]*>', layout())
        self.assertEqual(len(styles), 2)
        for style in styles:
            self.assertIn('sound="_common_sound_corner_button_menu"', style)

    def test_corner_buttons_keep_their_own_select_sound(self):
        # Corner buttons are bound with AddEventCallback, as NetStream and BHBB
        # do, so nothing replaces the button's own listeners.
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        helper = probe[probe.index('void bind_corner('):]
        helper = helper[:helper.index('\n}\n')]
        self.assertIn('AddEventCallback(ui::ButtonBase::CB_BTN_DECIDE, action,', helper)
        self.assertNotIn('SetEventCallback', helper)
        sources = ''.join((ROOT / 'src/paf_ui' / name).read_text(encoding='utf8')
                          for name in ['probe.cpp', 'shorts_page.cpp', 'watch_page.cpp'])
        corners = re.findall(r'<corner_button id="(\w+)"', layout())
        self.assertEqual(sorted(corners), sorted(['nav_search', 'nav_more', 'channel_back', 'shorts_portrait_more',
                                                  'control_more', 'control_back', 'post_image_back', 'search_back']))
        for corner in corners:
            self.assertNotRegex(sources, r'\bbind\(\w+, "%s"' % corner)
        for call in ['bind_corner(home, nav[i], i);', 'bind_corner(home, "channel_back"',
                     'bind_corner(home, "shorts_portrait_more"', 'bind_corner(watch, "control_back"',
                     'bind_corner(watch, "control_more"', 'bind_corner(post_image_viewer, "post_image_back"',
                     'bind_corner(info, "search_back"']:
            self.assertIn(call, sources)
        self.assertNotIn('corner_action', probe)

    def test_search_corner_pops_in_at_start_like_the_bottom_corner(self):
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        ready = probe[probe.index('void ready(Plugin *loaded) {'):]
        corner = ready.index('show_main_bottom_corner();')
        search = ready.index('home->FindChild("nav_search")->Show(common::transition::Type_Reset);')
        self.assertLess(corner, search)


if __name__ == '__main__':
    unittest.main()
