"""Page swipes play the system's flick sound; portrait Shorts keep taps on the video."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding='utf8')


class PageSwipeSoundTests(unittest.TestCase):
    def test_sound_comes_from_the_firmware(self):
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('constexpr uint32_t page_swipe_sound = 0x5cec89a1;', probe)
        helper = probe[probe.index('void play_page_swipe_sound() {'):]
        helper = helper[:helper.index('\n}\n')]
        self.assertIn('play_common_sound(paf::IDParam(page_swipe_sound),', helper)
        common = probe[probe.index('void play_common_sound('):]
        common = common[:common.index('\n}\n')]
        self.assertIn('app_framework->GetCommonSound(id,', common)
        self.assertIn('output->PlaySound(', common)
        # Nothing is bundled: no WAV in the resources.
        self.assertFalse(list((ROOT / 'resource').rglob('*.wav')))

    def test_each_pager_plays_it_when_a_swipe_changes_page(self):
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('if (step) play_page_swipe_sound();\n            settle_home_pager(', probe)
        channel = read('src/paf_ui/channel_page.cpp')
        self.assertIn('channel_target = step ? position + step : -1;\n        if (step) play_page_swipe_sound();', channel)
        watch = read('src/paf_ui/watch_page.cpp').replace('\r\n', '\n')
        self.assertIn('const int target_before=watch_pager.target;', watch)
        self.assertIn('if (dragged && watch_pager.target!=target_before) play_page_swipe_sound();', watch)

    def test_portrait_side_panel_does_not_cover_the_video(self):
        shorts = read('src/paf_ui/shorts_page.cpp')
        self.assertIn('if (!preview) side->SetSize(portrait ? 0 : 344, portrait ? 0 : 512, 0);', shorts)


if __name__ == '__main__':
    unittest.main()
