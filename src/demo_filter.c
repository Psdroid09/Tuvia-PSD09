/* Tuvia — demo mode's English-only home filter. See demo_filter.h.
 * Free of psp2, so the host tests link it. */
#include "demo_filter.h"

#include <string.h>

/* Letters of scripts other than Latin. Latin, its extensions, combining
 * marks, general punctuation, symbols and emoji are not listed. */
static int non_latin(unsigned c) {
    return (c >= 0x0370 && c <= 0x1CFF) ||   /* Greek .. Ol Chiki: Cyrillic, Hebrew, Arabic, Indic, Thai, Hangul Jamo */
           (c >= 0x2C00 && c <= 0x2C5F) ||   /* Glagolitic */
           (c >= 0x2D00 && c <= 0x2DFF) ||   /* Georgian supplement, Tifinagh, Ethiopic ext., Cyrillic ext. */
           (c >= 0x2E80 && c <= 0xA4CF) ||   /* CJK radicals, CJK punctuation, kana, bopomofo, Hangul compat., CJK, Yi */
           (c >= 0xA500 && c <= 0xA6FF) ||   /* Vai, Cyrillic ext. B, Bamum */
           (c >= 0xA800 && c <= 0xABFF) ||   /* Syloti Nagri .. Meetei Mayek, incl. Hangul Jamo ext. */
           (c >= 0xAC00 && c <= 0xD7FF) ||   /* Hangul syllables */
           (c >= 0xF900 && c <= 0xFAFF) ||   /* CJK compatibility ideographs */
           (c >= 0xFB1D && c <= 0xFDFF) ||   /* Hebrew and Arabic presentation forms */
           (c >= 0xFE70 && c <= 0xFEFE) ||   /* Arabic presentation forms B */
           (c >= 0xFF00 && c <= 0xFFEF) ||   /* full-width forms: CJK titles' ｜！（） and half-width kana */
           (c >= 0x10000 && c <= 0x1BCFF) || /* historic scripts, Tangut, kana supplement */
           (c >= 0x20000 && c <= 0x3FFFF);   /* CJK extensions */
}

int vt_demo_text_is_latin(const char *utf8) {
    const unsigned char *s = (const unsigned char *)(utf8 ? utf8 : "");
    while (*s) {
        unsigned c = *s, extra = 0;
        if (c < 0x80) { s++; continue; }
        if (c >= 0xF0) { c &= 0x07; extra = 3; }
        else if (c >= 0xE0) { c &= 0x0F; extra = 2; }
        else if (c >= 0xC0) { c &= 0x1F; extra = 1; }
        else { s++; continue; } /* stray continuation byte */
        s++;
        for (unsigned i = 0; i < extra && (*s & 0xC0) == 0x80; i++) c = (c << 6) | (*s++ & 0x3F);
        if (non_latin(c)) return 0;
    }
    return 1;
}

int vt_demo_filter_videos(yt_video_list_t *list) {
    if (!list) return 0;
    int kept = 0;
    for (int i = 0; i < list->count; i++) {
        const yt_video_t *video = &list->items[i];
        if (!vt_demo_text_is_latin(video->title) || !vt_demo_text_is_latin(video->channel)) continue;
        if (kept != i) list->items[kept] = *video;
        kept++;
    }
    const int dropped = list->count - kept;
    list->count = kept;
    return dropped;
}
