"""The diagnostics logs are written by a background thread, never by callers."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AsyncLogTests(unittest.TestCase):
    def test_logging_never_waits_on_storage(self):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("A host C compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            executable = Path(directory) / "log-test"
            fixture = ROOT / "tests/fixtures/log"
            subprocess.run([compiler, "-std=gnu99", "-Wall", "-Wextra", "-Werror",
                "-I" + str(fixture), "-I" + str(ROOT / "src"),
                str(ROOT / "src/log.c"), str(fixture / "harness.c"), "-lpthread",
                "-o", str(executable)], check=True)
            files = Path(directory) / "storage"
            files.mkdir()
            run = subprocess.run([str(executable), str(files)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_ui_log_and_exit_paths_use_the_buffered_logger(self):
        runtime = (ROOT / "src/paf_ui/runtime.c").read_text(encoding="utf8")
        body = runtime[runtime.index("void vt_paf_log("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("vt_log_boot(message);", body)
        self.assertNotIn("sceIoOpen", body)
        probe = (ROOT / "src/paf_ui/probe.cpp").read_text(encoding="utf8")
        self.assertEqual(probe.count("sceKernelExitProcess(0)"), probe.count("vt_log_flush(); sceKernelExitProcess(0)")
                         + probe.count("vt_log_flush();\n    sceKernelExitProcess(0)"))


if __name__ == "__main__":
    unittest.main()
