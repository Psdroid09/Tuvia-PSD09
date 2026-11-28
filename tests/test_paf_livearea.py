"""LiveArea assets: indexed PNGs, template wiring, and the launch parameter hook."""
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CONTENTS = ROOT / 'sce_sys/livearea/contents'

HARNESS = r'''
#include "paf_ui/launch_param.h"
#include <stdio.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    CHECK(vt_launch_shortcut("psla:shorts") == VT_SHORTCUT_SHORTS);
    CHECK(vt_launch_shortcut("psla:search") == VT_SHORTCUT_SEARCH);
    CHECK(vt_launch_shortcut("psla:subscriptions") == VT_SHORTCUT_SUBSCRIPTIONS);
    CHECK(vt_launch_shortcut("psla:account") == VT_SHORTCUT_ACCOUNT);
    CHECK(vt_launch_shortcut("psla:") == VT_SHORTCUT_NONE);
    CHECK(vt_launch_shortcut("psla:shortsx") == VT_SHORTCUT_NONE);
    CHECK(vt_launch_shortcut("shorts") == VT_SHORTCUT_NONE);
    CHECK(vt_launch_shortcut("") == VT_SHORTCUT_NONE);
    CHECK(vt_launch_shortcut(0) == VT_SHORTCUT_NONE);
    puts("launch param ok");
    return 0;
}
'''


def png_info(path):
    data = path.read_bytes()
    assert data[:8] == b'\x89PNG\r\n\x1a\n', path
    width, height, depth, color = struct.unpack('>IIBB', data[16:26])
    return width, height, depth, color


class LiveAreaTests(unittest.TestCase):
    def test_template_files_exist_and_are_packaged(self):
        template = (CONTENTS / 'template.xml').read_text(encoding='utf8')
        self.assertIn('<livearea style="a3"', template)
        images = re.findall(r'>([\w.]+\.png)</', template)
        self.assertEqual(set(images), {'bg0.png', 'startup.png'} | {'frame%d.png' % i for i in range(1, 6)})
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf8')
        for name in images + ['template.xml']:
            self.assertTrue((CONTENTS / name).is_file(), name)
            self.assertIn('FILE sce_sys/livearea/contents/%s sce_sys/livearea/contents/%s' % (name, name), cmake)

    def test_images_are_indexed_at_the_livearea_sizes(self):
        # The LiveArea rejects truecolor PNGs.
        for path in CONTENTS.glob('*.png'):
            width, height, depth, color = png_info(path)
            self.assertEqual((depth, color), (8, 3), path.name)
        self.assertEqual(png_info(CONTENTS / 'bg0.png')[:2], (840, 500))
        self.assertEqual(png_info(CONTENTS / 'startup.png')[:2], (280, 158))
        template = (CONTENTS / 'template.xml').read_text(encoding='utf8')
        for width, height, name in re.findall(r'width="(\d+)" height="(\d+)"[^>]*>(frame\d\.png)<', template):
            self.assertEqual(png_info(CONTENTS / name)[:2], (int(width), int(height)), name)

    def test_pic0_is_indexed_full_screen_and_packaged(self):
        # The picture behind the app while it starts.
        self.assertEqual(png_info(ROOT / 'sce_sys/pic0.png'), (960, 544, 8, 3))
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf8')
        self.assertIn('FILE sce_sys/pic0.png sce_sys/pic0.png', cmake)

    def test_buttons_launch_the_app_with_a_parameter(self):
        template = (CONTENTS / 'template.xml').read_text(encoding='utf8')
        self.assertEqual(re.findall(r'<target>psla:(\w+)</target>', template),
                         ['shorts', 'search', 'subscriptions', 'account'])
        source = (ROOT / 'src/paf_ui/launch_param.c').read_text(encoding='utf8')
        self.assertIn('sceAppMgrGetAppParam(param)', source)
        self.assertIn('vt_paf_log(line);', source)
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        self.assertIn('run_shortcut(sceKernelGetProcessTimeWide());', probe)
        runner = probe[probe.index('void run_shortcut('):]
        runner = runner[:runner.index('\n}\n')]
        self.assertIn('const int requested = vt_launch_param_poll(now);', runner)
        # Back out one layer at a time, then use the destination's own action.
        self.assertIn('back(0, nullptr, nullptr, nullptr);', runner)
        self.assertIn('action(0, nullptr, nullptr, reinterpret_cast<void *>(static_cast<intptr_t>(target)));', runner)
        self.assertIn('if (now > shortcut_deadline)', runner)
        self.assertIn('src/paf_ui/launch_param.c', (ROOT / 'CMakeLists.txt').read_text(encoding='utf8'))

    def test_launch_parameters_map_to_shortcuts(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('A host C compiler is required')
        scratch = ROOT / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            harness = Path(directory) / 'harness.c'
            harness.write_text(HARNESS, encoding='utf8')
            executable = Path(directory) / 'launch-param-test'
            subprocess.run([compiler, '-std=c99', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                            str(ROOT / 'src/paf_ui/launch_param.c'), str(harness), '-o', str(executable)], check=True)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == '__main__':
    unittest.main()
