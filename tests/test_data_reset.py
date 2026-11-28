"""Settings offers Clear data instead of Exit: confirm, quit, wipe on next launch."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding='utf8').replace('\r\n', '\n')


class DataResetTests(unittest.TestCase):
    def test_wipe_on_next_launch(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('A host C compiler is required')
        scratch = ROOT / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            fixture = ROOT / 'tests/fixtures/data_reset'
            executable = Path(directory) / 'data-reset-test'
            subprocess.run([compiler, '-std=gnu99', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(fixture), '-I' + str(ROOT / 'src'),
                            str(ROOT / 'src/data_reset.c'), str(fixture / 'harness.c'), '-o', str(executable)],
                           check=True)
            storage = Path(directory) / 'storage'
            storage.mkdir()
            run = subprocess.run([str(executable), str(storage)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_settings_offers_clear_data_with_confirmation(self):
        options = read('src/paf_ui/player_options.cpp')
        self.assertIn('const VtSettingChoice clear = {vt_str(S_CLEAR_DATA), clear_data_action};', options)
        self.assertNotIn('{vt_str(S_EXIT), 300}', options)
        probe = read('src/paf_ui/probe.cpp')
        self.assertIn('menu(vt_str(S_CLEAR_DATA), vt_str(S_CLEAR_DATA_CONFIRM), vt_str(S_CLEAR_DATA), '
                      'clear_data_confirm_action);', probe)
        self.assertIn('if (vt_data_reset_request() == 0) { quitting = true;', probe)

    def test_wipe_runs_before_anything_logs(self):
        probe = read('src/paf_ui/probe.cpp')
        main = probe[probe.index('int main() {'):]
        self.assertLess(main.index('vt_data_reset_apply();'), main.index('vt_paf_load()'))
        self.assertIn('src/data_reset.c', read('CMakeLists.txt'))

    def test_strings_in_every_complete_language(self):
        for lang in ['en', 'zh-t', 'zh-s']:
            table = read('resource/locale/%s.xml' % lang)
            for key in ['msg_clear_data', 'msg_clear_data_confirm', 'msg_err_clear_data']:
                self.assertIn('id="%s"' % key, table, lang)


if __name__ == '__main__':
    unittest.main()
