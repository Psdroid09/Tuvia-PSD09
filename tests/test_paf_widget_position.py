"""Verify the actual vector adapter against the firmware output-first ABI."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class WidgetPositionAbiTests(unittest.TestCase):
    def test_output_buffer_receiver_reference_alignment_and_coordinates(self):
        compiler = shutil.which("c++")
        if not compiler:
            self.skipTest("A host C++ compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            executable = Path(directory) / "position-test"
            fixture = ROOT / "tests/fixtures/paf_settings"
            subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I" + str(fixture), "-I" + str(ROOT / "src"),
                str(ROOT / "src/paf_ui/widget_position.cpp"), str(fixture / "position_harness.cpp"),
                "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)
