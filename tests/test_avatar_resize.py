"""Large avatars (a channel header's 900px image) are requested at drawing size."""
from pathlib import Path
import ctypes.util
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "yt/avatar.h"
#include <jansson.h>
#include <stdio.h>
#include <string.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    char url[512];
    snprintf(url, sizeof url, "https://yt3.googleusercontent.com/abc=s900-c-k-c0x00ffffff-no-rj");
    CHECK(yt_avatar_resize(url, sizeof url, 88));
    CHECK(!strcmp(url, "https://yt3.googleusercontent.com/abc=s88-c-k-c0x00ffffff-no-rj"));
    snprintf(url, sizeof url, "https://yt3.ggpht.com/xyz=s48");
    CHECK(yt_avatar_resize(url, sizeof url, 88) && !strcmp(url, "https://yt3.ggpht.com/xyz=s88"));
    /* No size option, or not a size: left alone. */
    snprintf(url, sizeof url, "https://i.ytimg.com/vi/abc/hqdefault.jpg");
    CHECK(!yt_avatar_resize(url, sizeof url, 88) && !strcmp(url, "https://i.ytimg.com/vi/abc/hqdefault.jpg"));
    snprintf(url, sizeof url, "https://yt3.ggpht.com/a=w1060-fcrop64");
    CHECK(!yt_avatar_resize(url, sizeof url, 88));
    /* Too small a buffer for the result: unchanged. */
    char tiny[32]; snprintf(tiny, sizeof tiny, "https://yt3.ggpht.com/x=s9");
    CHECK(!yt_avatar_resize(tiny, sizeof tiny, 1234567) && !strcmp(tiny, "https://yt3.ggpht.com/x=s9"));

    json_error_t error;
    /* Only the 900px image on offer, as in channelMetadataRenderer.avatar. */
    json_t *big = json_loads("{\"thumbnails\":[{\"url\":\"https://yt3.googleusercontent.com/abc=s900-c-k-no-rj\","
                             "\"width\":900,\"height\":900}]}", 0, &error);
    yt_avatar_pick(url, sizeof url, big);
    CHECK(!strcmp(url, "https://yt3.googleusercontent.com/abc=s88-c-k-no-rj"));
    /* A size near the drawn one is kept as offered. */
    json_t *card = json_loads("{\"thumbnails\":[{\"url\":\"https://yt3.ggpht.com/abc=s68-c-k\",\"width\":68}]}",
                              0, &error);
    yt_avatar_pick(url, sizeof url, card);
    CHECK(!strcmp(url, "https://yt3.ggpht.com/abc=s68-c-k"));
    /* Never enlarged: a small size without a width (comments) stays. */
    json_t *small = json_loads("{\"thumbnails\":[{\"url\":\"https://yt3.ggpht.com/abc=s48\"}]}", 0, &error);
    yt_avatar_pick(url, sizeof url, small);
    CHECK(!strcmp(url, "https://yt3.ggpht.com/abc=s48"));
    json_decref(big); json_decref(card); json_decref(small);
    puts("avatar resize ok");
    return 0;
}
'''


class AvatarResizeTests(unittest.TestCase):
    def test_large_avatars_are_requested_small(self):
        cc, jansson = shutil.which("cc"), ctypes.util.find_library("jansson")
        if not cc or not jansson:
            self.skipTest("A host C compiler and libjansson are required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            harness = Path(directory) / "harness.c"
            harness.write_text(HARNESS, encoding="utf8")
            executable = Path(directory) / "avatar-resize"
            subprocess.run([cc, "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"),
                "-I" + str(ROOT / "external/jansson"), str(ROOT / "src/yt/avatar.c"), str(harness),
                "-l:" + jansson, "-o", str(executable)], check=True)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
