#include "media/live_dvr.h"
#include <ctype.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* YouTube's DVR MPD provides exact per-segment durations and the lmt versions
 * required by the signed muxed HLS endpoint. Changing sq alone yields 404 on
 * old segments. Keep this small index; serve at most 32 entries to FFmpeg. */
#define DVR_MAX_SEGMENTS 65536
typedef struct { const char *attrs, *body, *close, *end; } Element;

static int element(const char *text, const char *limit, const char *name, Element *out) {
    size_t n = strlen(name);
    for (const char *p = text; p && p < limit; ++p) {
        if (*p != '<' || (size_t)(limit - p) <= n + 1 || strncmp(p + 1, name, n) ||
            !(isspace((unsigned char)p[n + 1]) || p[n + 1] == '>' || p[n + 1] == '/')) continue;
        const char *end = p + n + 1;
        char quote = 0;
        for (; end < limit; ++end) {
            if (quote) { if (*end == quote) quote = 0; }
            else if (*end == '\'' || *end == '"') quote = *end;
            else if (*end == '>') break;
        }
        if (end == limit) return -1;
        out->attrs = p + n + 1; out->body = end + 1;
        if (end[-1] == '/') { out->close = end; out->end = end + 1; return 1; }
        char closing[64];
        if (snprintf(closing, sizeof closing, "</%s>", name) >= (int)sizeof closing) return -1;
        const char *close = strstr(end + 1, closing);
        if (!close || close >= limit) return -1;
        out->close = close; out->end = close + strlen(closing); return 1;
    }
    return 0;
}

static int attr(const Element *el, const char *name, char *out, size_t cap) {
    const char *p = el->attrs, *limit = el->body - 1;
    while (p < limit) {
        while (p < limit && isspace((unsigned char)*p)) ++p;
        if (p == limit || *p == '/') break;
        const char *key = p;
        while (p < limit && !isspace((unsigned char)*p) && *p != '=') ++p;
        const char *key_end = p;
        while (p < limit && isspace((unsigned char)*p)) ++p;
        if (p == limit || *p++ != '=') return -1;
        while (p < limit && isspace((unsigned char)*p)) ++p;
        if (p == limit || (*p != '\'' && *p != '"')) return -1;
        char quote = *p++; const char *value = p;
        while (p < limit && *p != quote) ++p;
        if (p == limit) return -1;
        const char *local = key;
        for (const char *k = key; k < key_end; ++k) if (*k == ':') local = k + 1;
        if ((size_t)(key_end - local) == strlen(name) && !strncmp(local, name, key_end - local)) {
            size_t n = (size_t)(p - value);
            if (n >= cap || memchr(value, '&', n)) return -1;
            memcpy(out, value, n); out[n] = 0; return 1;
        }
        ++p;
    }
    return 0;
}

static int number(const Element *el, const char *key, uint64_t *value, int required) {
    char text[32]; int found = attr(el, key, text, sizeof text);
    if (found <= 0) return found < 0 || required ? -1 : 0;
    if (!isdigit((unsigned char)text[0])) return -1;
    char *end; unsigned long long result = strtoull(text, &end, 10);
    if (*end || result == ULLONG_MAX) return -1;
    *value = result; return 1;
}

static int reserve(VtLiveDvr *index, size_t count) {
    if (count > DVR_MAX_SEGMENTS) return -1;
    if (count <= index->capacity) return 0;
    size_t capacity = index->capacity ? index->capacity * 2 : 1024;
    if (capacity < count) capacity = count;
    if (capacity > DVR_MAX_SEGMENTS) capacity = DVR_MAX_SEGMENTS;
    void *data = realloc(index->segments, capacity * sizeof *index->segments);
    if (!data) return -1;
    index->segments = data; index->capacity = capacity; return 0;
}

static int timeline(VtLiveDvr *index, const Element *list) {
    uint64_t sequence = 0, scale = 1, offset = 0;
    if (number(list, "startNumber", &sequence, 0) < 0 || number(list, "timescale", &scale, 0) < 0 ||
        number(list, "presentationTimeOffset", &offset, 0) < 0 || !scale || scale > 1000000000) return -1;
    Element times, entry;
    if (element(list->body, list->close, "SegmentTimeline", &times) != 1) return -1;
    uint64_t time = offset;
    unsigned discontinuities = 0;
    const char *at = times.body;
    int found;
    while ((found = element(at, times.close, "S", &entry)) == 1) {
        uint64_t duration, repeat = 0;
        int timestamp = number(&entry, "t", &time, 0);
        if (timestamp < 0 || (!index->count && sequence && !timestamp) ||
            number(&entry, "d", &duration, 1) < 0 || !duration || duration > scale * 3600 ||
            number(&entry, "r", &repeat, 0) < 0 || repeat >= DVR_MAX_SEGMENTS ||
            time < offset || time - offset > UINT64_MAX / 1000000 ||
            reserve(index, index->count + repeat + 1) < 0) return -1;
        char sid[32]; int disc = attr(&entry, "sid", sid, sizeof sid);
        if (disc < 0) return -1;
        for (uint64_t i = 0; i <= repeat; ++i) {
            if (time > UINT64_MAX - duration || time - offset > UINT64_MAX / 1000000 || sequence == UINT64_MAX) return -1;
            VtDvrSegment item = {.start_us = (time - offset) * 1000000 / scale,
                .duration_us = duration * 1000000 / scale, .sequence = sequence++,
                .discontinuities = discontinuities, .discontinuity = disc && !i};
            if (index->count && item.start_us < index->segments[index->count - 1].start_us +
                index->segments[index->count - 1].duration_us) return -1;
            if (!item.duration_us) return -1;
            index->segments[index->count++] = item;
            if (item.discontinuity) ++discontinuities;
            time += duration;
        }
        at = entry.end;
    }
    return found < 0 || index->count < 6 ? -1 : 0;
}

static int versions(VtLiveDvr *index, const char *xml, const char *end, int id, int audio) {
    Element rep, entry; const char *at = xml; int found;
    while ((found = element(at, end, "Representation", &rep)) == 1) {
        char rep_id[64], wanted[16];
        snprintf(wanted, sizeof wanted, "%d", id);
        if (attr(&rep, "id", rep_id, sizeof rep_id) != 1) return -1;
        at = rep.end;
        if (strcmp(rep_id, wanted)) continue;
        size_t count = 0; at = rep.body;
        while ((found = element(at, rep.close, "SegmentURL", &entry)) == 1) {
            char media[128]; uint64_t sequence, lmt; int length = 0;
            if (count >= index->count || attr(&entry, "media", media, sizeof media) != 1 ||
                sscanf(media, "sq/%" SCNu64 "/lmt/%" SCNu64 "%n", &sequence, &lmt, &length) != 2 ||
                media[length] || sequence != index->segments[count].sequence) return -1;
            if (audio) index->segments[count].audio_lmt = lmt;
            else index->segments[count].video_lmt = lmt;
            ++count; at = entry.end;
        }
        return found < 0 || count != index->count ? -1 : 0;
    }
    return -1;
}

static int video_itag(const char *url) {
    const char *p = strstr(url, "/itag/"); int mux = p ? atoi(p + 6) : 0;
    switch (mux) { case 91: return 160; case 92: return 133; case 93: return 134;
        case 94: return 135; case 95: return 136; case 96: return 137;
        case 300: return 298; case 301: return 299; default: return 0; }
}

VtLiveDvr *vt_live_dvr_parse(const char *mpd, const char *muxed_segment) {
    if (!mpd || !muxed_segment || strstr(mpd, "<!DOCTYPE") || strstr(mpd, "<!ENTITY")) return NULL;
    const char *sq = strstr(muxed_segment, "/sq/"); int itag = video_itag(muxed_segment);
    if (!sq || !itag || !strstr(sq, "/goap/lmt%3D") || !strstr(sq, "/govp/lmt%3D")) return NULL;
    Element root, period, list;
    const char *end = mpd + strlen(mpd);
    if (element(mpd, end, "MPD", &root) != 1 || element(root.body, root.close, "Period", &period) != 1 ||
        element(period.body, period.close, "SegmentList", &list) != 1)
        return NULL;
    Element extra;
    if (element(period.end, end, "Period", &extra) != 0) return NULL;
    VtLiveDvr *index = calloc(1, sizeof *index);
    if (!index) return NULL;
    size_t length = (size_t)(sq - muxed_segment);
    index->prefix = malloc(length + 1);
    if (!index->prefix) { vt_live_dvr_free(index); return NULL; }
    memcpy(index->prefix, muxed_segment, length); index->prefix[length] = 0;
    if (timeline(index, &list) < 0 || versions(index, period.body, period.close, itag, 0) < 0 ||
        versions(index, period.body, period.close, itag == 160 || itag == 133 ? 139 : 140, 1) < 0) {
        vt_live_dvr_free(index); return NULL;
    }
    uint64_t earliest = 0;
    char depth[64]; int has_depth = attr(&root, "timeShiftBufferDepth", depth, sizeof depth);
    if (number(&root, "earliestMediaSequence", &earliest, 0) < 0 || has_depth < 0) {
        vt_live_dvr_free(index); return NULL;
    }
    if (has_depth) {
        double seconds = 0; int length = 0;
        if (sscanf(depth, "PT%lfS%n", &seconds, &length) != 1 || depth[length] || !(seconds > 0 && seconds < 31536000)) {
            vt_live_dvr_free(index); return NULL;
        }
        index->depth_us = (uint64_t)(seconds * 1000000);
    }
    if (earliest > index->segments[0].sequence) {
        uint64_t drop = earliest - index->segments[0].sequence;
        if (drop > index->count || index->count - drop < 6) { vt_live_dvr_free(index); return NULL; }
        index->count -= (size_t)drop;
        memmove(index->segments, index->segments + drop, index->count * sizeof *index->segments);
    }
    return index;
}

void vt_live_dvr_free(VtLiveDvr *index) {
    if (index) { free(index->segments); free(index->prefix); free(index); }
}

int vt_live_dvr_sequence(const char *url, uint64_t *sequence) {
    const char *sq = strstr(url, "/sq/");
    if (!sq || !isdigit((unsigned char)sq[4])) return -1;
    char *end; unsigned long long value = strtoull(sq + 4, &end, 10);
    if (*end != '/' || value == ULLONG_MAX) return -1;
    *sequence = value; return 0;
}

static const VtDvrSegment *by_sequence(const VtLiveDvr *index, uint64_t sequence) {
    if (!index || !index->count || sequence < index->segments[0].sequence) return NULL;
    uint64_t offset = sequence - index->segments[0].sequence;
    return offset < index->count ? &index->segments[offset] : NULL;
}

char *vt_live_dvr_url(const VtLiveDvr *index, uint64_t sequence) {
    const VtDvrSegment *item = by_sequence(index, sequence);
    if (!item) return NULL;
    size_t cap = strlen(index->prefix) + 224;
    char *url = malloc(cap);
    if (url) snprintf(url, cap, "%s/sq/%" PRIu64 "/goap/lmt%%3D%" PRIu64 "/govp/lmt%%3D%" PRIu64
        "/dur/%.3f/file/seg.ts", index->prefix, sequence, item->audio_lmt, item->video_lmt, item->duration_us / 1000000.0);
    return url;
}

size_t vt_live_dvr_find(const VtLiveDvr *index, uint64_t position_ms) {
    size_t lo = vt_live_dvr_oldest(index), hi = index->count > 5 ? index->count - 5 : 0;
    if (lo > hi) return hi;
    if (position_ms == UINT64_MAX) return hi;
    while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        if (index->segments[mid].start_us / 1000 <= position_ms) lo = mid; else hi = mid - 1;
    }
    return lo;
}

size_t vt_live_dvr_oldest(const VtLiveDvr *index) {
    if (!index->depth_us || !index->count) return 0;
    const VtDvrSegment *last = &index->segments[index->count - 1];
    uint64_t end = last->start_us + last->duration_us;
    uint64_t earliest = end > index->depth_us ? end - index->depth_us : 0;
    size_t lo = 0, hi = index->count - 1;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (index->segments[mid].start_us < earliest) lo = mid + 1; else hi = mid;
    }
    return lo;
}

char *vt_live_dvr_playlist(const VtLiveDvr *index, size_t first, size_t count, int ended) {
    if (!index || first >= index->count || !count || count > 32) return NULL;
    size_t oldest = vt_live_dvr_oldest(index);
    if (first < oldest) first = oldest;
    if (count > index->count - first) count = index->count - first;
    size_t cap = (strlen(index->prefix) + 320) * count + 256, used;
    char *text = malloc(cap);
    if (!text) return NULL;
    uint64_t target = 1;
    for (size_t i = first; i < first + count; ++i) {
        uint64_t duration = (index->segments[i].duration_us + 999999) / 1000000;
        if (duration > target) target = duration;
    }
    used = (size_t)snprintf(text, cap, "#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:%" PRIu64
        "\n#EXT-X-MEDIA-SEQUENCE:%" PRIu64 "\n#EXT-X-DISCONTINUITY-SEQUENCE:%u\n", target,
        index->segments[first].sequence, index->segments[first].discontinuities);
    for (size_t i = first; i < first + count; ++i) {
        const VtDvrSegment *item = &index->segments[i]; char *url = vt_live_dvr_url(index, item->sequence);
        if (!url) { free(text); return NULL; }
        used += (size_t)snprintf(text + used, cap - used, "%s#EXTINF:%.6f,\n%s\n",
            item->discontinuity ? "#EXT-X-DISCONTINUITY\n" : "", item->duration_us / 1000000.0, url);
        free(url);
    }
    if (ended && first + count == index->count) snprintf(text + used, cap - used, "#EXT-X-ENDLIST\n");
    return text;
}

int vt_live_dvr_append(VtLiveDvr *index, const char *playlist) {
    if (!index || !index->count) return -1;
    const char *seq = strstr(playlist, "#EXT-X-MEDIA-SEQUENCE:");
    if (!seq) return -1;
    uint64_t sequence = strtoull(seq + 22, NULL, 10), duration = 0;
    int disc = 0;
    for (const char *p = playlist; p && *p;) {
        const char *nl = strchr(p, '\n'); size_t length = nl ? (size_t)(nl - p) : strlen(p);
        if (!strncmp(p, "#EXTINF:", 8)) {
            double value = strtod(p + 8, NULL);
            if (!(value > 0 && value < 3600)) return -1;
            duration = (uint64_t)(value * 1000000.0 + .5);
        } else if (length == 20 && !strncmp(p, "#EXT-X-DISCONTINUITY", 20)) disc = 1;
        else if (*p != '#' && *p != '\r' && length) {
            const VtDvrSegment previous = index->segments[index->count - 1];
            if (sequence > previous.sequence) {
                const char *audio = strstr(p, "/goap/lmt%3D"), *video = strstr(p, "/govp/lmt%3D");
                if (sequence != previous.sequence + 1 || !duration || !audio || !video ||
                    (nl && (audio > nl || video > nl)) || reserve(index, index->count + 1) < 0) return -1;
                VtDvrSegment item = {.start_us = previous.start_us + previous.duration_us, .duration_us = duration,
                    .sequence = sequence, .audio_lmt = strtoull(audio + 12, NULL, 10),
                    .video_lmt = strtoull(video + 12, NULL, 10), .discontinuity = disc,
                    .discontinuities = previous.discontinuities + previous.discontinuity};
                index->segments[index->count++] = item;
            }
            ++sequence; duration = 0; disc = 0;
        }
        p = nl ? nl + 1 : NULL;
    }
    return 0;
}
