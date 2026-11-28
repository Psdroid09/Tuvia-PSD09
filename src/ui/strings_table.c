/* Tuvia — where the UI text lives at runtime.
 *
 * The text itself is in resource/locale/<lang>.xml, BHBB-style string sets
 * compiled into the RCO's string table. At startup the UI thread reads each
 * language from PAF (Plugin::GetString) and installs it here as UTF-8; after
 * that the tables never change, so the backend threads can read them freely.
 * English also has a generated built-in copy (strings_en.c) for the moments
 * before PAF has loaded and for the host tests.
 *
 * Deliberately free of psp2 and of the language setting, so the host tests
 * can link it. */
#include "ui/strings.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

extern const char *const vt_strings_en[VT_STR_COUNT];
extern const char *const vt_string_ids[VT_STR_COUNT];

static const char *g_loaded[VT_LANG_CHOICE_COUNT][VT_STR_COUNT];

static const char *const g_codes[VT_LANG_CHOICE_COUNT] = {
    [VT_LANG_AUTO] = "auto",
    [VT_LANG_DE] = "de", [VT_LANG_EN] = "en", [VT_LANG_ES] = "es",
    [VT_LANG_PT] = "pt", [VT_LANG_IT] = "it", [VT_LANG_FR] = "fr",
    [VT_LANG_ZH_TW] = "zh-TW", [VT_LANG_ZH_CN] = "zh-CN",
};

static int valid(VtLangChoice lang, VtStringId id) {
    return lang > VT_LANG_AUTO && lang < VT_LANG_CHOICE_COUNT && (int)id >= 0 && id < VT_STR_COUNT;
}

const char *vt_string_id(VtStringId id) {
    if ((int)id < 0 || id >= VT_STR_COUNT) return NULL;
    return vt_string_ids[id];
}

int vt_strings_install(VtLangChoice lang, VtStringId id, const char *utf8) {
    if (!valid(lang, id) || !utf8 || !utf8[0]) return 0;
    if (lang != VT_LANG_EN && !strcmp(utf8, vt_strings_en[id])) return 0;
    size_t size = strlen(utf8) + 1;
    char *copy = malloc(size);
    if (!copy) return 0;
    memcpy(copy, utf8, size);
    /* Published once; readers on other threads see either nothing or all of it. */
    const char *old = __atomic_exchange_n(&g_loaded[lang][id], copy, __ATOMIC_ACQ_REL);
    (void)old; /* never freed: a reader may still hold it */
    return 1;
}

int vt_strings_install_utf16(VtLangChoice lang, VtStringId id, const uint16_t *text) {
    if (!text || !text[0]) return 0;
    size_t units = 0;
    while (text[units]) units++;
    /* At most 3 bytes per UTF-16 unit (a surrogate pair is 4 bytes for 2). */
    char *utf8 = malloc(units * 3 + 1);
    if (!utf8) return 0;
    size_t n = 0;
    for (size_t i = 0; i < units; i++) {
        uint32_t c = text[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < units && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (text[++i] - 0xDC00);
        } else if (c >= 0xD800 && c <= 0xDFFF) {
            c = 0xFFFD; /* a lone surrogate */
        }
        if (c < 0x80) utf8[n++] = (char)c;
        else if (c < 0x800) {
            utf8[n++] = (char)(0xC0 | (c >> 6));
            utf8[n++] = (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            utf8[n++] = (char)(0xE0 | (c >> 12));
            utf8[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
            utf8[n++] = (char)(0x80 | (c & 0x3F));
        } else {
            utf8[n++] = (char)(0xF0 | (c >> 18));
            utf8[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
            utf8[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
            utf8[n++] = (char)(0x80 | (c & 0x3F));
        }
    }
    utf8[n] = 0;
    const int stored = vt_strings_install(lang, id, utf8);
    free(utf8);
    return stored;
}

const char *vt_str_in(VtLangChoice lang, VtStringId id) {
    if (!valid(lang, id)) return NULL;
    const char *s = __atomic_load_n(&g_loaded[lang][id], __ATOMIC_ACQUIRE);
    if (!s && lang == VT_LANG_EN) s = vt_strings_en[id];
    return s;
}

int vt_lang_available(VtLangChoice lang) {
    if (lang == VT_LANG_AUTO || lang == VT_LANG_EN) return 1;
    if (lang <= VT_LANG_AUTO || lang >= VT_LANG_CHOICE_COUNT) return 0;
    for (int id = 0; id < VT_STR_COUNT; id++)
        if (__atomic_load_n(&g_loaded[lang][id], __ATOMIC_ACQUIRE)) return 1;
    return 0;
}

const char *vt_lang_code(VtLangChoice lang) {
    if ((int)lang < 0 || lang >= VT_LANG_CHOICE_COUNT) return "?";
    return g_codes[lang];
}
