#include "paf_ui/search_headers.h"
#include <cassert>

void paf::ui::ListView::SetSegmentHeader(int segment, Widget *header, bool floating, bool sticky) {
    assert(segment >= 0 && segment < SearchLayout::SEGMENTS);
    assert(!floating && !sticky);
    // Replacing a native segment's header releases its previous widget.
    if (headers[segment]) headers[segment]->alive = false;
    assert(header && header->alive);
    for (int i = 0; i < SearchLayout::SEGMENTS; ++i)
        if (i != segment) assert(headers[i] != header);
    headers[segment] = header;
    ++header_calls;
}

int main() {
    paf::ui::ListView list;
    paf::ui::Widget objects[SearchLayout::SEGMENTS];
    paf::ui::Widget *headers[SearchLayout::SEGMENTS];
    for (int i = 0; i < SearchLayout::SEGMENTS; ++i) headers[i] = &objects[i];
    vt_search_bind_headers(&list, headers);
    // All -> Videos -> Shorts -> Playlists -> Channels, followed by new queries.
    const int first_segments[] = {0, 1, 2, 3, 0, 2, 1, 0};
    for (int repeat = 0; repeat < 200; ++repeat) {
        for (int first : first_segments) {
            const float top_inset = repeat % 2 ? 84 : 96;
            vt_search_resize_headers(headers, first, top_inset);
            assert(list.header_calls == SearchLayout::SEGMENTS);
            float height = 0;
            for (int i = 0; i < SearchLayout::SEGMENTS; ++i) {
                assert(objects[i].alive && !objects[i].active);
                assert(list.headers[i] == &objects[i]);
                assert(objects[i].size.data[0] == 856);
                assert(objects[i].size.data[1] == (i == first ? top_inset : 0));
                height += objects[i].size.data[1];
            }
            assert(height == top_inset);
        }
    }
}
