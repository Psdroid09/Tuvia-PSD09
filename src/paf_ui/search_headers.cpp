/* GPL-3.0-only. Each native list segment retains its own header. */
#include "paf_ui/search_headers.h"

void vt_search_bind_headers(paf::ui::ListView *list, paf::ui::Widget *const *headers) {
    for (int i = 0; i < SearchLayout::SEGMENTS; ++i) {
        headers[i]->SetActivate(false);
        list->SetSegmentHeader(i, headers[i], false, false);
    }
}

void vt_search_resize_headers(paf::ui::Widget *const *headers, int first_segment, float top_inset) {
    for (int i = 0; i < SearchLayout::SEGMENTS; ++i)
        headers[i]->SetSize(856, i == first_segment ? top_inset : 0, 0);
}
