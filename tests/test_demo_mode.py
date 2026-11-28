"""The hidden Debug menu and its demo mode (English-only home feed)."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def source(path):
    return (ROOT / path).read_text(encoding='utf8')


def body(text, start):
    begin = text.index(start)
    return text[begin:text.index('\n}\n', begin)]


class DemoFilterTests(unittest.TestCase):
    def test_filter_keeps_latin_script_only(self):
        cc = shutil.which('cc')
        if not cc:
            self.skipTest('Host C compiler required')
        (ROOT / 'build/tmp').mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as work:
            binary = Path(work) / 'demo-filter'
            subprocess.run([cc, '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                            str(ROOT / 'tests/fixtures/demo_filter/harness.c'), str(ROOT / 'src/demo_filter.c'),
                            '-o', str(binary)], check=True)
            run = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn('src/demo_filter.c', source('CMakeLists.txt'))


class DebugMenuTests(unittest.TestCase):
    def test_twenty_taps_on_the_about_text_open_the_debug_menu(self):
        internal = source('src/paf_ui/probe_internal.h')
        self.assertIn('constexpr unsigned debug_unlock_taps = 20;', internal)
        settings = body(source('src/paf_ui/player_options.cpp'), 'void show_app_settings() {')
        self.assertIn('about_body, debug_unlock_taps, debug_menu_action}', settings)
        # "Version 01.xx", never "PAF 01.xx" (user decision).
        self.assertIn('vt_str(S_ABOUT_VERSION), "01.', settings)
        self.assertNotIn('PAF 01.', settings)
        native = source('src/paf_ui/native_settings.cpp')
        # The version stays plain text: no button, a tap listener on the label.
        self.assertNotIn('<button id=\\"about_version\\"', native)
        self.assertIn('<label id=\\"about_message\\" title=\\"about_body\\" style=\\"heading\\"/>', native)
        create = body(native, 'int32_t postcreate(')
        self.assertIn('strcmp(id, "about_message")) return 0;', create)
        # The label itself never gets a tap; on the device (01.63) its fourth
        # ancestor does, and only that one listens.
        self.assertIn('constexpr unsigned about_tap_level = 4;', native)
        self.assertIn('target = target->GetParent()', create)
        self.assertIn('target->AddEventCallback(paf::ui::Handler::CB_TOUCH_RELEASE, about_touched', create)
        self.assertNotIn('EnableEvent', create)
        touched = body(native, 'void about_touched(')
        self.assertIn('now - last_tap_us < tap_gap_us', touched)
        self.assertIn('if (version_taps < unlock_taps) return;', touched)
        # Counted per visit: opening Settings starts again from zero.
        self.assertIn('version_taps = 0;', body(native, 'bool vt_settings_open('))
        probe = source('src/paf_ui/probe.cpp')
        self.assertIn('else if (id == debug_menu_action) show_debug_menu();', probe)

    def test_debug_menu_toggles_demo_mode_and_reloads_home(self):
        menu = body(source('src/paf_ui/player_options.cpp'), 'void show_debug_menu() {')
        self.assertIn('vt_str(S_DEMO_MODE)', menu)
        self.assertIn('pb_demo_mode() ? 1 : 0', menu)
        probe = source('src/paf_ui/probe.cpp')
        toggle = probe[probe.index('id == demo_mode_off_action || id == demo_mode_on_action'):]
        toggle = toggle[:toggle.index('else if (id == clear_data_confirm_action)')]
        self.assertIn('pb_set_demo_mode(on)', toggle)
        self.assertIn('preferences_need_refresh = true;', toggle)

    def test_demo_mode_filters_only_the_home_tab(self):
        backend = source('src/paf_ui/backend.c')
        self.assertIn('VITUBE_DATA_DIR "/demo.flag"', backend)
        self.assertIn('load_demo_mode();', body(backend, 'static void execute(void) {'))
        home = body(backend, 'static void demo_filter_home(void) {')
        for kind in ['request.kind == PB_HOME', 'request.option >= 100 && request.option < 105',
                     'request.option & PB_MORE_HOME', 'vt_demo_filter_videos(']:
            self.assertIn(kind, home)
        # A mostly filtered page is topped up from the following pages.
        self.assertIn('yt_video_page_continue(list->continuation', home)
        self.assertIn('result.result = cancel ? -2 : ret;\n    demo_filter_home();', backend)
        self.assertIn('(yt_page_source_t)(request.option & ~PB_MORE_HOME)', backend)
        probe = source('src/paf_ui/probe.cpp')
        self.assertIn('queued.option = feed.continuation_source | (pane.category >= 0 ? PB_MORE_HOME : 0);', probe)


if __name__ == '__main__':
    unittest.main()
