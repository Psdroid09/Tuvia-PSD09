"""Text conversion for PAF widgets, and the font locale chosen for Chinese."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <cassert>
#include <cstdio>
#include <string>
namespace paf { typedef std::basic_string<wchar_t> wstring; }
// FUNCTION_UNDER_TEST
static std::u32string codepoints(const paf::wstring &text) {
    std::u32string out;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned unit = static_cast<unsigned>(text[i]) & 0xFFFF;
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < text.size()) {
            unsigned low = static_cast<unsigned>(text[++i]) & 0xFFFF;
            out += char32_t(0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00));
        } else out += char32_t(unit);
    }
    return out;
}
int main() {
    // Plain, Chinese (Traditional and Simplified) and a 4-byte emoji survive.
    assert(codepoints(wide("ViTube")) == U"ViTube");
    assert(codepoints(wide("\xe8\xa7\x80\xe7\x9c\x8b \xe8\xa7\x82\xe7\x9c\x8b")) == U"觀看 观看");
    assert(codepoints(wide("\xf0\x9f\x98\x80")) == U"\U0001F600");
    // The variation selector after an emoji, zero-width and bidi marks, and a BOM vanish.
    assert(codepoints(wide("\xe2\x9d\xa4\xef\xb8\x8f!")) == U"❤!");
    assert(codepoints(wide("a\xe2\x80\x8b" "b\xe2\x80\x8d" "c\xe2\x80\x8f" "d")) == U"abcd");
    assert(codepoints(wide("\xe2\x80\xaex\xe2\x80\xac" "y\xe2\x81\xa0z\xef\xbb\xbf")) == U"xyz");
    // Broken UTF-8 still becomes U+FFFD rather than disappearing.
    assert(codepoints(wide("a\xff" "b\xe2\x80")) == U"a�b�");
    std::puts("wide passed");
    return 0;
}
'''


class TextTests(unittest.TestCase):
    def test_wide_drops_invisible_format_characters(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('Host C++ compiler required')
        source = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        function = re.search(r'paf::wstring wide\(const char \*text\) \{.*?\n\}', source, re.S)
        self.assertIsNotNone(function)
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as work:
            harness = Path(work) / 'wide.cpp'
            harness.write_text(HARNESS.replace('// FUNCTION_UNDER_TEST', function.group()), encoding='utf8')
            binary = Path(work) / 'wide'
            subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror', str(harness), '-o', str(binary)],
                           check=True)
            run = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_chinese_interfaces_run_under_a_chinese_font_locale(self):
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        mapping = probe[probe.index('Locale font_locale_for(VtLangChoice lang) {'):]
        mapping = mapping[:mapping.index('\n}\n')]
        self.assertIn('VT_LANG_ZH_CN) return Locale_ZH_S;', mapping)
        self.assertIn('VT_LANG_ZH_TW) return Locale_ZH_T;', mapping)
        self.assertIn('return system_font_locale;', mapping)
        # Chosen before the framework exists, from the stored settings only
        # (sceAppUtilInit must not run before the settings adapter's own call).
        main = probe[probe.index('int main() {'):]
        self.assertLess(main.index('params.locale = applied_font_locale'), main.index('new paf::Framework(params)'))
        self.assertIn('vt_lang_stored()', main)
        self.assertIn('yt_region_stored()', main)
        self.assertNotIn('yt_region_load()', main)
        # SampleInit's font options stay untouched (the ExtraFont flags broke CJK).
        self.assertNotIn('params.pvf_option |=', main)
        self.assertNotIn('params.pvf_option =', main)
        # Language changes reach the framework through update_navigation_labels().
        labels = probe[probe.index('void update_navigation_labels() {'):]
        self.assertIn('apply_font_locale();', labels[:labels.index('\n}\n')])


if __name__ == '__main__':
    unittest.main()
