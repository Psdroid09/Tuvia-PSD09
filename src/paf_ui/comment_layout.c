#include "paf_ui/comment_layout.h"
void vt_comment_layout(unsigned lines,int has_text,int has_replies,VtCommentLayout *out) {
    if (lines>VT_COMMENT_LINE_LIMIT) lines=VT_COMMENT_LINE_LIMIT;
    if (has_text && !lines) lines=1;
    out->body_height=has_text?lines*VT_COMMENT_LINE_PITCH+4.0f:0;
    out->open_height=54+out->body_height+4;
    out->replies_top=out->open_height;
    out->row_height=out->open_height+(has_replies?32:0)+8;
}
