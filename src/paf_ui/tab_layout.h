/* GPL-3.0-only. Sizes a row of text tabs to their translated labels. */
#ifndef VT_TAB_LAYOUT_H
#define VT_TAB_LAYOUT_H
#ifdef __cplusplus
extern "C" {
#endif
/* Estimated advance of UTF-8 text at font_size pixels. PAF offers no text
 * measurement before drawing, so this uses per-class glyph widths: CJK,
 * kana and Hangul are a full em, Latin letters roughly half of one. */
float vt_text_estimate_width(const char *utf8, float font_size);
/* Lays n tabs left to right from `left`: each tab is its text plus `padding`
 * (at least `min_width`), separated by `gap`. If the row would pass `right`,
 * padding and gaps shrink first, then the tabs themselves (labels ellipsize);
 * spare room is shared out over the tabs, so the row always spans
 * `left`..`right`. Writes each tab's center x and width. */
void vt_tab_layout(const char *const *labels, int n, float font_size, float left, float right,
    float padding, float min_width, float gap, float *center, float *width);
#ifdef __cplusplus
}
#endif
#endif
