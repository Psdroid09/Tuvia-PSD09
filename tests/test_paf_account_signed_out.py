"""Signed out, the personal page header reads Sign in, has no banner, and signs in on tap."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding='utf8').replace('\r\n', '\n')


class SignedOutAccountTests(unittest.TestCase):
    def test_grey_base_is_its_own_plane(self):
        layout = read('resource/vitube.xml')
        hero = layout[layout.index('<plane id="account_hero"'):layout.index('id="account_profile_overlay"')]
        self.assertIn('<plane id="account_hero" style="_common_style_plane_transparent">', hero)
        self.assertIn('<plane id="account_hero_base" style="account_banner_base">', hero)

    def test_header_when_signed_out(self):
        account = read('src/paf_ui/account_page.cpp')
        self.assertIn('logged_in ? "YouTube" : vt_str(S_SIGN_IN));', account)
        self.assertIn('for (const char *id : {"account_hero_base", "account_banner_scrim"}) {', account)
        self.assertIn('if (logged_in) widget->Show(); else widget->Hide();', account)
        self.assertIn('account_page->FindChild("account_banner_tap")->SetActivate(!logged_in || account_banner_ready);',
                      account)

    def test_tapping_the_header_signs_in(self):
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('if (logged_in) show_account_overlay(!account_overlay_visible, true);\n        else sign_in();', probe)


if __name__ == '__main__':
    unittest.main()
