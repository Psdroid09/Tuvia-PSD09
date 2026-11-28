"""The account history preview survives empty refreshes and local snapshots."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class HistoryPreviewTests(unittest.TestCase):
    def test_history_results_preserve_the_visible_account_entries(self):
        compiler = shutil.which("c++")
        if not compiler:
            self.skipTest("Host C++ compiler required")
        with tempfile.TemporaryDirectory(dir=ROOT / "build/tmp") as tmp:
            binary = Path(tmp) / "history-preview"
            subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
                            "-I" + str(ROOT / "src"), str(ROOT / "tests/fixtures/history_preview.cpp"),
                            "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
