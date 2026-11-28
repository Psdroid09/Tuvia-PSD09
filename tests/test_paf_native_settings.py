"""Run the real settings adapter against a controlled firmware API boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativeSettingsLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("c++")
        if not compiler:
            raise unittest.SkipTest("A host C++ compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        cls.work = tempfile.TemporaryDirectory(dir=scratch)
        cls.harness = Path(cls.work.name) / "settings-test"
        fixture = ROOT / "tests/fixtures/paf_settings"
        cc = shutil.which("cc")
        if not cc:
            raise unittest.SkipTest("A host C compiler is required")
        strings = []
        for source in [ROOT / "src/ui/strings_en.c", ROOT / "tests/fixtures/strings_en_stub.c"]:
            obj = Path(cls.work.name) / (source.stem + ".o")
            subprocess.run([cc, "-c", "-Wall", "-Werror", "-I" + str(ROOT / "src"), str(source), "-o", str(obj)], check=True)
            strings.append(str(obj))
        subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
            "-I" + str(fixture), "-I" + str(ROOT / "src"),
            str(ROOT / "src/paf_ui/native_settings.cpp"), str(fixture / "harness.cpp"),
            *strings, "-o", str(cls.harness)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_open_select_cancel_and_repeat_without_reload_or_terminate(self):
        subprocess.run([str(self.harness), "repeat"], check=True, timeout=10)

    def test_failed_loader_does_not_capture_parent_input(self):
        subprocess.run([str(self.harness), "load_failure"], check=True, timeout=10)

    def test_failed_show_restores_parent_with_deferred_callback(self):
        subprocess.run([str(self.harness), "show_failure"], check=True, timeout=10)

    def test_selection_retries_until_native_page_exists_then_waits_for_close(self):
        subprocess.run([str(self.harness), "page_not_ready"], check=True, timeout=10)

    def test_missing_appsettings_module_never_queues_native_callbacks(self):
        subprocess.run([str(self.harness), "missing_module"], check=True, timeout=10)

    def test_module_disappearing_before_callback_cannot_call_unresolved_import(self):
        subprocess.run([str(self.harness), "lost_module"], check=True, timeout=10)

    def test_firmware_picker_exposes_exact_options_and_uses_the_current_value(self):
        subprocess.run([str(self.harness), "picker"], check=True, timeout=10)

    def test_multiple_preference_rows_apply_without_closing_the_settings_page(self):
        subprocess.run([str(self.harness), "preferences"], check=True, timeout=10)
