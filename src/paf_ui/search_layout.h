/* GPL-3.0-only. Stable result identities across native search-list segments. */
#ifndef VT_SEARCH_LAYOUT_H
#define VT_SEARCH_LAYOUT_H
#include <algorithm>
#include <vector>

struct SearchLayout {
    enum { BANNERS, FIRST_VIDEOS, CHANNELS, MORE_VIDEOS, SEGMENTS };
    enum { FIRST_VIDEO_COUNT = 3 * 4 };
    std::vector<int> banners, channels;
    int videos = 0;

    void update(const std::vector<double> &subscribers, int video_count) {
        banners.clear(); channels.clear();
        videos = video_count;
        double highest = 0;
        for (double count : subscribers) if (count > highest) highest = count;
        for (size_t i = 0; i < subscribers.size(); ++i) {
            const double count = subscribers[i];
            const bool banner = count > 100000 || (count > 10000 && count == highest);
            (banner ? banners : channels).push_back(static_cast<int>(i));
        }
        std::stable_sort(banners.begin(), banners.end(), [&](int a, int b) {
            return subscribers[a] > subscribers[b];
        });
    }
    int count(int segment) const {
        if (segment == BANNERS) return static_cast<int>(banners.size());
        if (segment == CHANNELS) return static_cast<int>(channels.size());
        if (segment == FIRST_VIDEOS) return std::min(videos, int(FIRST_VIDEO_COUNT));
        if (segment == MORE_VIDEOS) return std::max(0, videos - FIRST_VIDEO_COUNT);
        return 0;
    }
    int index(int segment, int cell) const {
        if (cell < 0 || cell >= count(segment)) return -1;
        if (segment == BANNERS) return banners[cell];
        if (segment == CHANNELS) return channels[cell];
        return segment == FIRST_VIDEOS ? cell : cell + FIRST_VIDEO_COUNT;
    }
    bool featured(int channel) const {
        return std::find(banners.begin(), banners.end(), channel) != banners.end();
    }
    int first_segment() const {
        for (int i = 0; i < SEGMENTS; ++i) if (count(i)) return i;
        return BANNERS;
    }
    int tail_segment() const {
        for (int i = SEGMENTS - 1; i >= 0; --i) if (count(i)) return i;
        return BANNERS;
    }
};
#endif
