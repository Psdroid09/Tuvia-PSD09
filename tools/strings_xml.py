"""Tuvia's UI text, kept as one BHBB-style string set per language.

resource/locale/<lang>.xml is the source of every on-screen text:

    <stringset>
      <string src="Retry" id="msg_retry" />
    </stringset>

The RCO compiles them into its <stringtable> (see resource/vitube.xml), and
the app reads them through PAF at startup. The keys and their order stay in
src/ui/strings.h (S_RETRY reads id "msg_retry"). src/ui/strings_en.c is
generated from en.xml: it is the fallback before PAF has loaded and what the
host tests link against.

Usage:
  python tools/strings_xml.py sync-en    # en.xml -> src/ui/strings_en.c
  python tools/strings_xml.py check      # en.c up to date with en.xml
"""
import re
import sys
from pathlib import Path
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
LOCALE_DIR = ROOT / 'resource/locale'
HEADER = ROOT / 'src/ui/strings.h'
EN_C = ROOT / 'src/ui/strings_en.c'


def keys():
    """The S_ keys in enum order (VT_STR_COUNT excluded)."""
    text = HEADER.read_text(encoding='utf8')
    body = text[text.index('typedef enum {'):text.index('VT_STR_COUNT')]
    return re.findall(r'^\s*(S_[A-Z0-9_]+),', body, re.M)


def xml_id(key):
    return 'msg_' + key[2:].lower()


def text_to_c_literal(text):
    return text.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t')


def read_xml(path):
    root = ElementTree.parse(path).getroot()
    assert root.tag == 'stringset', path
    out = {}
    for node in root.findall('string'):
        sid, src = node.get('id'), node.get('src')
        assert sid not in out, (path, sid)
        out[sid] = src
    return out


def render_en_c():
    order = keys()
    strings = read_xml(LOCALE_DIR / 'en.xml')
    missing = [k for k in order if xml_id(k) not in strings]
    assert not missing, ('en.xml must have every key', missing)
    lines = ['/* GENERATED from resource/locale/en.xml by tools/strings_xml.py sync-en. Do not edit:',
             ' * change en.xml and run the tool. This English table is the fallback before PAF',
             ' * has loaded the RCO string table, and what the host tests link against. */',
             '#include "ui/strings.h"', '',
             'const char *const vt_strings_en[VT_STR_COUNT] = {']
    lines += ['    [%s] = "%s",' % (k, text_to_c_literal(strings[xml_id(k)])) for k in order]
    lines += ['};', '', "/* Each key's id in the RCO string table. */",
              'const char *const vt_string_ids[VT_STR_COUNT] = {']
    lines += ['    [%s] = "%s",' % (k, xml_id(k)) for k in order]
    lines += ['};', '']
    return '\n'.join(lines)


def main(command):
    if command == 'sync-en':
        EN_C.write_bytes(render_en_c().encode('utf8'))
        print('wrote', EN_C.relative_to(ROOT))
    elif command == 'check':
        current = EN_C.read_bytes().decode('utf8').replace('\r\n', '\n')
        if current != render_en_c():
            sys.exit('src/ui/strings_en.c is out of date: run python tools/strings_xml.py sync-en')
        print('strings_en.c matches en.xml')
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '')
