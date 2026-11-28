"""Exercise the native OAuth dialog boundary, including late/cancel events."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativeDialogLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("c++")
        if not compiler:
            raise unittest.SkipTest("A host C++ compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        cls.work = tempfile.TemporaryDirectory(dir=scratch)
        cls.harness = Path(cls.work.name) / "dialog-test"
        fixture = ROOT / "tests/fixtures/paf_settings"
        subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
            "-I" + str(fixture), "-I" + str(ROOT / "src"),
            str(ROOT / "src/paf_ui/native_dialog.cpp"), str(fixture / "dialog_harness.cpp"),
            "-o", str(cls.harness)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_code_updates_completion_cancel_and_stale_events(self):
        subprocess.run([str(self.harness), "repeat"], check=True, timeout=10)

    def test_cancel_queued_dialog_without_showing_it(self):
        subprocess.run([str(self.harness), "cancel_before_show"], check=True, timeout=10)

    def test_failed_show_reports_error_and_releases_parent(self):
        subprocess.run([str(self.harness), "show_failure"], check=True, timeout=10)

    def test_absent_native_module_cannot_reach_weak_import(self):
        subprocess.run([str(self.harness), "missing_module"], check=True, timeout=10)

    def test_qr_uses_native_scroll_dialog_and_cancel_ignores_late_image(self):
        subprocess.run([str(self.harness), "qr"], check=True, timeout=10)

    def test_missing_native_qr_view_keeps_manual_code_available(self):
        subprocess.run([str(self.harness), "qr_fallback"], check=True, timeout=10)

    def test_share_action_runs_once_after_close_and_login_remains_unchanged(self):
        subprocess.run([str(self.harness), "share_action"], check=True, timeout=10)

    def test_closing_share_cancels_pending_browser_action(self):
        subprocess.run([str(self.harness), "share_action_cancel"], check=True, timeout=10)

    def test_yes_no_dialog_confirms_only_explicit_yes(self):
        subprocess.run([str(self.harness), "confirmation"], check=True, timeout=10)
