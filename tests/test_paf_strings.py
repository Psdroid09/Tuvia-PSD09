"""The string catalogue is complete where it must be, and the UI does not hard-code text."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import sys
import unittest
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
# Calls that put text on screen.
UI_CALLS = r'(?:label|notice|menu|show_info|vt_dialog_open|vt_dialog_message|vt_dialog_finish|vt_dialog_action|' \
           r'vt_dialog_confirm|vt_dialog_qr|native_picker|native_choices|show_native_settings)'
# Literals that are names, not words: allowed anywhere.
ALLOWED = {'YouTube', 'Tuvia'}


LOCALES = ROOT / 'resource/locale'
UNREVIEWED = ROOT / 'translations/unreviewed'
# Sets that must be complete. Any other set in resource/locale is a
# contributor's proofread translation and may be partial.
REQUIRED = {'en', 'zh-t', 'zh-s'}
# Names, paths and protocol words that must survive translation verbatim.
INVARIANT = ['YouTube', 'Google', 'ux0:', 'HTTP', 'MP4', 'Wi-Fi', 'returnyoutubedislike.com',
             'https://youtu.be/']
NARROW = {'msg_tab_home', 'msg_tab_subs', 'msg_nav_shorts', 'msg_nav_account'}


def keys():
    header = (ROOT / 'src/ui/strings.h').read_text(encoding='utf8')
    body = header[header.index('typedef enum {'):header.index('VT_STR_COUNT')]
    return ['msg_' + key[2:].lower() for key in re.findall(r'^\s*(S_[A-Z0-9_]+),', body, re.M)]


def built_sets():
    return sorted(p.stem for p in LOCALES.glob('*.xml'))


def string_set(name, folder=LOCALES):
    root = ElementTree.parse(folder / ('%s.xml' % name)).getroot()
    assert root.tag == 'stringset'
    entries = {}
    for node in root.findall('string'):
        assert node.get('id') not in entries, node.get('id')
        entries[node.get('id')] = node.get('src')
    return entries


def conversions(text):
    """printf conversions in order: "%s likes (%ld)" -> "sd"; "%%" consumes nothing."""
    return ''.join(re.findall(r'%(?!%)[-+ #0-9.*hlLzjt]*([diouxXeEfgGaAcspn])', text.replace('%%', '')))


class StringCatalogueTests(unittest.TestCase):
    def test_catalogues_are_complete_and_format_safe(self):
        order = keys()
        english = string_set('en')
        sets = [(name, LOCALES) for name in built_sets()] + [(p.stem, UNREVIEWED) for p in UNREVIEWED.glob('*.xml')]
        self.assertTrue(REQUIRED <= set(built_sets()))
        for name, folder in sets:
            required = folder == LOCALES and name in REQUIRED
            entries = string_set(name, folder)
            unknown = set(entries) - set(order)
            self.assertFalse(unknown, '%s: ids not in strings.h: %s' % (name, sorted(unknown)))
            if required:
                missing = [k for k in order if k not in entries]
                self.assertFalse(missing, '%s must be complete; missing %s' % (name, missing))
            for sid, text in entries.items():
                en = english[sid]
                self.assertTrue(text, '%s: %s is empty' % (name, sid))
                # A translated format string that reads different arguments
                # passes review and then reads the wrong thing off the stack.
                self.assertEqual(conversions(text), conversions(en),
                                 '%s: %s: format conversions differ: en=%r %s=%r' % (name, sid, en, name, text))
                for word in INVARIANT:
                    self.assertEqual(text.count(word), en.count(word),
                                     '%s: %s: %r must appear as often as in English' % (name, sid, word))
                self.assertEqual(len(text) - len(text.lstrip(' ')), len(en) - len(en.lstrip(' ')), (name, sid))
                self.assertEqual(len(text) - len(text.rstrip(' ')), len(en) - len(en.rstrip(' ')), (name, sid))
                # Generous caps that only catch a runaway; navigation labels sit in narrow buttons.
                self.assertLessEqual(len(text), 14 if sid in NARROW else 160, '%s: %s: %r' % (name, sid, text))

    def test_runtime_store_converts_paf_utf16(self):
        cc = shutil.which('cc')
        if not cc:
            self.skipTest('Host C compiler required')
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as work:
            binary = Path(work) / 'strings-runtime'
            subprocess.run([cc, '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'src'),
                            str(ROOT / 'tests/fixtures/strings_runtime/harness.c'),
                            str(ROOT / 'src/ui/strings_table.c'), str(ROOT / 'src/ui/strings_en.c'),
                            '-o', str(binary)], check=True)
            run = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        # PAF's own Utf16ToUtf8 dropped every non-ASCII string on the device.
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        loader = probe[probe.index('void load_ui_strings() {'):]
        loader = loader[:loader.index('\n}\n')]
        self.assertNotIn('Utf16ToUtf8', loader)
        self.assertIn('vt_strings_install_utf16(set.lang,', loader)

    def test_english_fallback_matches_en_xml(self):
        run = subprocess.run([sys.executable, '-I', str(ROOT / 'tools/strings_xml.py'), 'check'],
                             capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_string_sets_are_compiled_into_the_rco(self):
        layout = (ROOT / 'resource/vitube.xml').read_text(encoding='utf8')
        table = layout[layout.index('<stringtable>'):layout.index('</stringtable>')]
        locales = dict((lid, src) for src, lid in re.findall(r'<locale src="locale/([\w-]+)\.xml" id="([\w-]+)" />', table))
        # Every PS Vita system locale has a set; untranslated ones use English.
        self.assertEqual(len(locales), 20)
        for lid, src in {'en': 'en', 'zh-t': 'zh-t', 'zh-s': 'zh-s', 'ja': 'en', 'ko': 'en'}.items():
            self.assertEqual(locales[lid], src)
        # Each locale reads a set that is built in, and every built set is used.
        self.assertEqual(sorted(set(locales.values())), built_sets())

    def test_unreviewed_translations_are_not_built_in(self):
        # Nobody proofread these; they wait for a contributor.
        self.assertEqual(sorted(p.stem for p in UNREVIEWED.glob('*.xml')), ['de', 'es', 'fr', 'it', 'pt-br'])
        layout = (ROOT / 'resource/vitube.xml').read_text(encoding='utf8')
        table = layout[layout.index('<stringtable>'):layout.index('</stringtable>')]
        locales = dict((lid, src) for src, lid in re.findall(r'<locale src="locale/([\w-]+)\.xml" id="([\w-]+)" />', table))
        # The languages the app offers already read their own set, so a
        # contributor only fills in resource/locale/<lang>.xml. Until then the
        # set is empty and the language stays out of Settings.
        for lid, name in {'de': 'de', 'es': 'es', 'fr': 'fr', 'it': 'it', 'pt': 'pt-br', 'pt-br': 'pt-br'}.items():
            self.assertEqual(locales[lid], name)
            self.assertEqual(string_set(name), {}, name)
        self.assertIn('${VITUBE_PAF_LOCALES}', (ROOT / 'cmake/Paf.cmake').read_text(encoding='utf8'))
        # Read through PAF on the UI thread, before any label is set.
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        loader = probe[probe.index('void load_ui_strings() {'):]
        loader = loader[:loader.index('\n}\n')]
        self.assertIn('plugin->SetLocale(set.locale);', loader)
        self.assertIn('plugin->GetString(IDParam(vt_string_id(static_cast<VtStringId>(id))))', loader)
        self.assertIn('vt_strings_install_utf16(set.lang,', loader)
        self.assertIn('plugin->SetLocale(restore);', loader)
        ready = probe[probe.index('void ready(Plugin *loaded) {'):]
        self.assertIn('plugin = loaded;\n    load_ui_strings();', ready)
        # No per-language C tables remain.
        self.assertEqual(sorted(p.name for p in (ROOT / 'src/ui').glob('strings_*.c')),
                         ['strings_en.c', 'strings_table.c'])

    def test_ui_text_comes_from_the_catalogue(self):
        literal = re.compile(UI_CALLS + r'\s*\(([^;]*)')
        # Pair quotes in order, so the code between two literals is never read as one.
        strings = re.compile(r'"((?:[^"\\]|\\.)*)"')
        offenders = []
        for path in sorted((ROOT / 'src/paf_ui').glob('*.cpp')):
            text = path.read_text(encoding='utf8')
            self.assertNotIn('translated(', text, path.name)
            self.assertNotIn('VT_LANG_ZH_TW ?', text, path.name)
            for number, line in enumerate(text.splitlines(), 1):
                for call in literal.finditer(line):
                    for word in strings.findall(call.group(1)):
                        letters = re.sub(r'\\x[0-9a-fA-F]{2}|\\[nt]', '', word)
                        # Widget ids are lower_snake_case and name no visible text.
                        if not re.search(r'[A-Za-z]{2}', letters) or word in ALLOWED or re.fullmatch(r'[a-z0-9_]+', word):
                            continue
                        offenders.append('%s:%d: "%s"' % (path.name, number, word))
        self.assertEqual(offenders, [], 'UI text must go through vt_str():\n' + '\n'.join(offenders))

    def test_labels_set_once_are_repainted_after_the_language_loads(self):
        # ready() runs before the backend loads the language, so labels it sets
        # once must be set again by update_navigation_labels().
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        start = probe.index('void update_navigation_labels() {')
        body = probe[start:probe.index('\n}\n', start)]
        for needed in ['S_CAT_ALL', 'S_CAT_NEWS', 'S_CAT_PODCASTS', 'S_CAT_MUSIC', 'S_CAT_LIVE', 'S_HISTORY',
                       'S_BACK_TO_COMMENTS', 'paint_channel_labels()']:
            self.assertIn(needed, body)

    def test_language_list_offers_only_complete_languages(self):
        source = (ROOT / 'src/paf_ui/player_options.cpp').read_text(encoding='utf8')
        self.assertIn('vt_lang_available(', source)
        self.assertNotIn('case PB_PREF_LANGUAGE: return VT_LANG_CHOICE_COUNT;', source)
        strings = (ROOT / 'src/ui/strings.c').read_text(encoding='utf8')
        self.assertRegex(strings, r'return vt_lang_available\(lang\) \? lang : VT_LANG_EN;')


if __name__ == '__main__':
    unittest.main()
