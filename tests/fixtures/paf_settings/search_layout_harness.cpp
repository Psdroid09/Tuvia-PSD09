#include "paf_ui/search_layout.h"
#include <cassert>
#include <set>

static void unique_identities(const SearchLayout &layout, int channels, int videos) {
    std::set<int> channel_ids, video_ids;
    for (int segment = 0; segment < SearchLayout::SEGMENTS; ++segment) {
        assert(layout.index(segment, -1) == -1);
        assert(layout.index(segment, layout.count(segment)) == -1);
        for (int cell = 0; cell < layout.count(segment); ++cell) {
            int index = layout.index(segment, cell);
            if (segment == SearchLayout::BANNERS || segment == SearchLayout::CHANNELS) {
                assert(index >= 0 && index < channels);
                assert(channel_ids.insert(index).second);
            } else {
                assert(index >= 0 && index < videos);
                assert(video_ids.insert(index).second);
            }
        }
    }
    assert(channel_ids.size() == static_cast<size_t>(channels));
    assert(video_ids.size() == static_cast<size_t>(videos));
}

int main() {
    SearchLayout layout;
    // Strict thresholds; the largest result above 10K also qualifies.
    layout.update({10000, 10001, 50000, 100000, 100001, 250000, 250000}, 30);
    assert((layout.banners == std::vector<int>{5, 6, 4}));
    assert((layout.channels == std::vector<int>{0, 1, 2, 3}));
    assert(layout.count(SearchLayout::FIRST_VIDEOS) == 12);
    assert(layout.count(SearchLayout::MORE_VIDEOS) == 18);
    assert(layout.first_segment() == SearchLayout::BANNERS);
    assert(layout.tail_segment() == SearchLayout::MORE_VIDEOS);
    unique_identities(layout, 7, 30);
    layout.update({10000}, 0);
    assert(layout.banners.empty());
    assert(layout.first_segment() == SearchLayout::CHANNELS);
    layout.update({10001, 10000, 10001}, 0);
    assert((layout.banners == std::vector<int>{0, 2}));
    layout.update({0, 9000}, 36);
    assert(layout.banners.empty());
    assert(layout.first_segment() == SearchLayout::FIRST_VIDEOS);
    assert(layout.count(SearchLayout::FIRST_VIDEOS) == 12);
    assert(layout.index(SearchLayout::MORE_VIDEOS, 0) == 12);
    // Small first pages never invent empty rows. Additional pages fill four
    // real rows before the compact channels, keeping card IDs unchanged.
    for (int videos = 0; videos <= 240; ++videos) {
        layout.update({50000, 0, 12000, 10000}, videos);
        assert((layout.banners == std::vector<int>{0}));
        unique_identities(layout, 4, videos);
        assert(layout.count(SearchLayout::FIRST_VIDEOS) == (videos < 12 ? videos : 12));
    }
    // A higher subscriber count arriving in a continuation can move an old
    // banner into the compact group without changing either channel's ID.
    layout.update({50000, 0, 12000, 10000, 80000}, 40);
    assert((layout.banners == std::vector<int>{4}));
    assert((layout.channels == std::vector<int>{0, 1, 2, 3}));
    unique_identities(layout, 5, 40);
    // Channel-only, video-only, and empty queries remain valid.
    layout.update({250000, 6000}, 0);
    assert(layout.tail_segment() == SearchLayout::CHANNELS);
    unique_identities(layout, 2, 0);
    layout.update({}, 24);
    unique_identities(layout, 0, 24);
    layout.update({}, 0);
    assert(layout.first_segment() == 0 && layout.tail_segment() == 0);
    unique_identities(layout, 0, 0);
}
