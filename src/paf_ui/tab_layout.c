/* GPL-3.0-only. Sizes a row of text tabs to their translated labels. */
#include "paf_ui/tab_layout.h"

static float ascii_em(unsigned char c) {
    switch (c) {
    case ' ': case 'i': case 'l': case 'j': case 'I': case '.': case ',': case '\'': case '!': case '|':
        return 0.28f;
    case 'f': case 't': case 'r':
        return 0.36f;
    case 'm': case 'w': case 'M': case 'W':
        return 0.86f;
    default:
        if (c >= 'A' && c <= 'Z') return 0.66f;
        if (c >= '0' && c <= '9') return 0.56f;
        return 0.54f;
    }
}

static int is_wide(unsigned cp) {
    return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) ||
           (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
           (cp >= 0xFFE0 && cp <= 0xFFE6) || cp >= 0x20000;
}

float vt_text_estimate_width(const char *utf8, float font_size) {
    const unsigned char *s = (const unsigned char *)(utf8 ? utf8 : "");
    float em = 0;
    while (*s) {
        unsigned cp = *s, extra = 0;
        if (cp < 0x80) { em += ascii_em((unsigned char)cp); ++s; continue; }
        if ((cp & 0xE0) == 0xC0) { cp &= 0x1F; extra = 1; }
        else if ((cp & 0xF0) == 0xE0) { cp &= 0x0F; extra = 2; }
        else if ((cp & 0xF8) == 0xF0) { cp &= 0x07; extra = 3; }
        else { ++s; continue; }
        ++s;
        while (extra && (*s & 0xC0) == 0x80) { cp = (cp << 6) | (*s & 0x3F); ++s; --extra; }
        if (extra) continue;
        em += is_wide(cp) ? 1.0f : 0.58f;
    }
    return em * font_size;
}

void vt_tab_layout(const char *const *labels, int n, float font_size, float left, float right,
    float padding, float min_width, float gap, float *center, float *width) {
    if (n <= 0) return;
    float text_total = 0, natural = 0;
    for (int i = 0; i < n; ++i) {
        const float text = vt_text_estimate_width(labels[i], font_size);
        width[i] = text + padding < min_width ? min_width : text + padding;
        text_total += text;
        natural += width[i];
    }
    natural += gap * (n - 1);
    const float available = right - left;
    if (natural > available) {
        /* Shrink the slack (padding, minimum-width fill and gaps) first. */
        const float slack = natural - text_total;
        const float over = natural - available;
        if (slack > 0 && over <= slack) {
            const float keep = 1.0f - over / slack;
            for (int i = 0; i < n; ++i) {
                const float text = vt_text_estimate_width(labels[i], font_size);
                width[i] = text + (width[i] - text) * keep;
            }
            gap *= keep;
        } else {
            const float scale = text_total > 0 ? available / text_total : 0;
            for (int i = 0; i < n; ++i) width[i] = vt_text_estimate_width(labels[i], font_size) * scale;
            gap = 0;
        }
    } else {
        /* Spread the spare room over the tabs so the row ends at `right`. */
        const float extra = (available - natural) / n;
        for (int i = 0; i < n; ++i) width[i] += extra;
    }
    float x = left;
    for (int i = 0; i < n; ++i) {
        center[i] = x + width[i] / 2;
        x += width[i] + gap;
    }
}
