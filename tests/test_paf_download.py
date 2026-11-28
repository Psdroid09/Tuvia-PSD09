"""Real streaming writer with simulated CDN and Vita file-I/O boundaries."""
from ctypes.util import find_library
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DownloadTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("cc")
        jansson = find_library("jansson")
        if not cc or not jansson:
            raise unittest.SkipTest("Host C compiler and Jansson required")
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / "build/tmp")
        cls.harness = Path(cls.work.name) / "download-test"
        fixture = ROOT / "tests/fixtures/download"
        subprocess.run([cc, "-Wall", "-Wextra", "-Werror", "-pthread",
            "-I" + str(fixture), "-I" + str(ROOT / "src"),
            "-I" + str(ROOT / "external/vita-https/include"),
            "-I" + str(ROOT / "external/jansson"),
            str(ROOT / "src/net/download.c"), str(fixture / "harness.c"),
            str(ROOT / "src/net/saved_video.c"), str(ROOT / "src/ui/strings_en.c"),
            str(ROOT / "tests/fixtures/strings_en_stub.c"), "-l:" + jansson, "-o", str(cls.harness)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def scenario(self, mode):
        with tempfile.TemporaryDirectory(dir=self.work.name) as cwd:
            subprocess.run([str(self.harness), str(mode)], cwd=cwd, check=True, timeout=5)

    def test_partial_writes_complete_mp4_and_reject_concurrent_start(self):
        self.scenario(0)

    def test_http_error_is_not_saved_as_mp4(self):
        self.scenario(1)

    def test_incomplete_content_length_removes_partial(self):
        self.scenario(2)

    def test_transport_failure_removes_partial(self):
        self.scenario(3)

    def test_disk_full_removes_partial(self):
        self.scenario(4)

    def test_cancellation_removes_partial(self):
        self.scenario(5)

    def test_shutdown_cancels_and_joins_active_transfer(self):
        self.scenario(6)

    def test_publish_failure_removes_partial(self):
        self.scenario(7)

    def test_existing_download_survives_second_download(self):
        self.scenario(8)

    def test_offline_library_lists_legacy_and_new_files_across_pages(self):
        self.scenario(9)

    def test_failed_metadata_write_keeps_incomplete_media_out_of_library(self):
        self.scenario(10)

    def test_active_card_gets_cover_real_progress_and_only_cancels_its_transfer(self):
        self.scenario(11)
