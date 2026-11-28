"""Category tabs are sized to their translated labels, not fixed widths."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "paf_ui/tab_layout.h"
#include <math.h>
#include <stdio.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static int layout(const char *const *labels, float *center, float *width) {
    vt_tab_layout(labels, 5, 27.0f, -240.0f, 366.0f, 30.0f, 72.0f, 14.0f, center, width);
    for (int i = 0; i < 5; ++i) {
        CHECK(width[i] > 0);
        if (i) CHECK(center[i] - width[i] / 2 >= center[i - 1] + width[i - 1] / 2 - 0.01f);
    }
    /* The row always spans the whole bar: no empty space at the right. */
    CHECK(fabsf(center[0] - width[0] / 2 + 240.0f) < 0.01f);
    CHECK(fabsf(center[4] + width[4] / 2 - 366.0f) < 0.01f);
    return 0;
}
int main(void) {
    CHECK(fabsf(vt_text_estimate_width("\xe6\x92\xad\xe5\xae\xa2", 27.0f) - 54.0f) < 0.01f);
    CHECK(vt_text_estimate_width("Podcasts", 27.0f) > vt_text_estimate_width("Live", 27.0f));
    CHECK(vt_text_estimate_width("", 27.0f) == 0.0f);
    CHECK(vt_text_estimate_width(0, 27.0f) == 0.0f);
    float center[5], width[5];
    /* English keeps Podcasts wider than the rest. */
    const char *en[] = {"All", "News", "Podcasts", "Music", "Live"};
    if (layout(en, center, width)) return 1;
    CHECK(width[2] > width[1] && width[2] > width[4]);
    /* Two-character Chinese labels get equal tabs and equal gaps. */
    const char *zh[] = {"\xe5\x85\xa8\xe9\x83\xa8", "\xe6\x96\xb0\xe9\x97\xbb", "\xe6\x92\xad\xe5\xae\xa2",
                        "\xe9\x9f\xb3\xe4\xb9\x90", "\xe7\x9b\xb4\xe6\x92\xad"};
    if (layout(zh, center, width)) return 1;
    for (int i = 1; i < 5; ++i) {
        CHECK(fabsf(width[i] - width[0]) < 0.01f);
        CHECK(fabsf((center[i] - center[i - 1]) - (center[1] - center[0])) < 0.01f);
    }
    /* Labels too long for the row still fit inside it. */
    const char *long_labels[] = {"Everything at once", "Breaking news today", "Podcasts and talk",
                                 "Music videos", "Live streams now"};
    if (layout(long_labels, center, width)) return 1;
    puts("tab layout ok");
    return 0;
}
'''


class TabLayoutTests(unittest.TestCase):
    def test_tabs_follow_label_widths(self):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("A host C compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            harness = Path(directory) / "harness.c"
            harness.write_text(HARNESS, encoding="utf8")
            executable = Path(directory) / "tab-layout-test"
            subprocess.run([compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"),
                str(ROOT / "src/paf_ui/tab_layout.c"), str(harness), "-lm", "-o", str(executable)], check=True)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_home_lays_out_tabs_after_each_language_change(self):
        probe = (ROOT / "src/paf_ui/probe.cpp").read_text(encoding="utf8")
        labels = probe[probe.index("void update_navigation_labels() {"):]
        self.assertIn("layout_category_tabs();", labels[:labels.index("\n}\n")])


if __name__ == "__main__":
    unittest.main()
