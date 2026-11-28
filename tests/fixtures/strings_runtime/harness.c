/* Host checks for src/ui/strings_table.c: text installed from PAF's UTF-16
 * strings, the English fallback, and which languages are offered. */
#include "ui/strings.h"

#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(void) {
    /* Before PAF: English comes from the built-in copy, nothing else is offered. */
    CHECK(vt_str_in(VT_LANG_EN, S_SETTINGS) && !strcmp(vt_str_in(VT_LANG_EN, S_SETTINGS), "Settings"));
    CHECK(vt_str_in(VT_LANG_ZH_TW, S_SETTINGS) == NULL);
    CHECK(vt_lang_available(VT_LANG_EN) && !vt_lang_available(VT_LANG_ZH_TW));
    CHECK(!strcmp(vt_string_id(S_SETTINGS), "msg_settings"));

    /* 01.56: every string with a non-ASCII character was lost on the way. */
    static const uint16_t chinese[] = {0x6E05, 0x9664, 0x8CC7, 0x6599, 0};      /* 清除資料 */
    CHECK(vt_strings_install_utf16(VT_LANG_ZH_TW, S_CLEAR_DATA, chinese));
    CHECK(!strcmp(vt_str_in(VT_LANG_ZH_TW, S_CLEAR_DATA), "\xe6\xb8\x85\xe9\x99\xa4\xe8\xb3\x87\xe6\x96\x99"));
    static const uint16_t accented[] = {'P', 'a', 'r', 'a', 'm', 0x00E8, 't', 'r', 'e', 's', 0};  /* Paramètres */
    CHECK(vt_strings_install_utf16(VT_LANG_FR, S_SETTINGS, accented));
    CHECK(!strcmp(vt_str_in(VT_LANG_FR, S_SETTINGS), "Param\xc3\xa8tres"));
    static const uint16_t pair[] = {'a', 0xD83D, 0xDE00, 'b', 0};               /* a😀b */
    CHECK(vt_strings_install_utf16(VT_LANG_ZH_CN, S_SETTINGS, pair));
    CHECK(!strcmp(vt_str_in(VT_LANG_ZH_CN, S_SETTINGS), "a\xf0\x9f\x98\x80" "b"));
    static const uint16_t lone[] = {0xDC00, 'x', 0};
    CHECK(vt_strings_install_utf16(VT_LANG_DE, S_SETTINGS, lone));
    CHECK(!strcmp(vt_str_in(VT_LANG_DE, S_SETTINGS), "\xef\xbf\xbd" "x"));
    static const uint16_t empty[] = {0};
    CHECK(!vt_strings_install_utf16(VT_LANG_ES, S_SETTINGS, empty));

    /* One string of its own is enough to be offered; the rest reads English. */
    CHECK(vt_lang_available(VT_LANG_ZH_TW) && vt_lang_available(VT_LANG_FR));
    CHECK(vt_str_in(VT_LANG_ZH_TW, S_RETRY) == NULL);
    /* A locale that points at en.xml returns English text: not stored, not offered. */
    static const uint16_t settings[] = {'S', 'e', 't', 't', 'i', 'n', 'g', 's', 0};
    CHECK(!vt_strings_install_utf16(VT_LANG_IT, S_SETTINGS, settings));
    CHECK(!vt_lang_available(VT_LANG_IT) && vt_str_in(VT_LANG_IT, S_SETTINGS) == NULL);
    CHECK(vt_strings_install_utf16(VT_LANG_EN, S_SETTINGS, settings));
    puts("strings runtime ok");
    return 0;
}
