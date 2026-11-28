/* GPL-3.0-only. Stable native headers for mixed search results. */
#ifndef VT_SEARCH_HEADERS_H
#define VT_SEARCH_HEADERS_H
#include <paf.h>

#include "paf_ui/search_layout.h"
void vt_search_bind_headers(paf::ui::ListView *list, paf::ui::Widget *const *headers);
void vt_search_resize_headers(paf::ui::Widget *const *headers, int first_segment, float top_inset);
#endif
