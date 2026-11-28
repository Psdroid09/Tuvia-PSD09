/* GPL-3.0-only. Geometry driven by native wrapped-text line counts. */
#ifndef VT_COMMENT_LAYOUT_H
#define VT_COMMENT_LAYOUT_H
#ifdef __cplusplus
extern "C" {
#endif
#define VT_COMMENT_LINE_LIMIT 4096
#define VT_COMMENT_LINE_PITCH 24
typedef struct {
    float body_height, open_height, replies_top, row_height;
} VtCommentLayout;
void vt_comment_layout(unsigned lines, int has_text, int has_replies,
                       VtCommentLayout *out);
#ifdef __cplusplus
}
#endif
#endif
