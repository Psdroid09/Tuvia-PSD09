"""Cold-start queue race, failed-init retry, and latest-request replay."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[1]
class StartupQueueTests(unittest.TestCase):
    def test_real_startup_gate_preserves_init_and_replays_only_after_success(self):
        cc = shutil.which('cc')
        if not cc:
            self.skipTest('Host C compiler required')
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as work:
            executable = Path(work) / 'startup-queue'
            subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
                '-I' + str(ROOT / 'src'), str(ROOT / 'src/paf_ui/startup_queue.c'),
                str(ROOT / 'tests/fixtures/startup_queue.c'), '-o', str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)
