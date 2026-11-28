/* ViTube — InnerTube response parsing (pure C + jansson, host-testable). */
#include "parse.h"
#include "yt/avatar.h"
#include "yt/search.h"

#include <jansson.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* The longest prefix of s that fits in n bytes without cutting a UTF-8
 * sequence: if the first excluded byte is a continuation byte, the sequence
 * it belongs to would be cut, so back off to that sequence's lead byte. A
 * sequence that ends exactly at n is kept whole. Titles cut mid-character
 * were not just a stray glyph: json_string() in store.c rejects invalid
 * UTF-8, so the history entry silently vanished. */
static size_t utf8_fit(const char *s, size_t n) {
    size_t len = strlen(s);
    if (len <= n) return len;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return n;
}

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = utf8_fit(src, cap - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* A continuation token is only useful whole. Reject oversized tokens rather
 * than sending a truncated cursor back to the API. */
static void set_continuation(char *dst, size_t cap, const char *token) {
    if (!token || strlen(token) >= cap) return;
    snprintf(dst, cap, "%s", token);
}

/* "text" objects come as {"runs":[{"text":..}, ..]} or {"simpleText":..};
 * runs are concatenated. */
static void copy_text(char *dst, size_t cap, json_t *node) {
    dst[0] = '\0';
    if (!node) return;
    const char *simple = json_string_value(node);
    if (!simple) simple = json_string_value(json_object_get(node, "simpleText"));
    if (!simple) simple = json_string_value(json_object_get(node, "content"));
    if (simple) { copy_str(dst, cap, simple); return; }
    json_t *runs = json_object_get(node, "runs");
    size_t i, used = 0;
    json_t *run;
    json_array_foreach(runs, i, run) {
        const char *t = json_string_value(json_object_get(run, "text"));
        if (!t) continue;
        size_t n = strlen(t);
        int clamped = 0;
        if (used + n >= cap) {
            n = utf8_fit(t, cap - 1 - used);
            clamped = 1;
        }
        memcpy(dst + used, t, n);
        used += n;
        /* Once a run was clamped nothing may follow it, even if the boundary
         * back-off left a few bytes free. */
        if (clamped || used >= cap - 1) break;
    }
    dst[used] = '\0';
}

/* Pick a thumbnail close to 320px wide (Vita list rows are small). */
static void pick_image(char *dst, size_t cap, json_t *thumbnail, int target_width) {
    dst[0] = '\0';
    json_t *thumbs = json_object_get(thumbnail, "thumbnails");
    /* Newer InnerTube viewModel nodes spell the same array "sources". */
    if (!thumbs) thumbs = json_object_get(thumbnail, "sources");
    size_t i;
    json_t *t;
    int best_delta = 1 << 30;
    json_array_foreach(thumbs, i, t) {
        int w = (int)json_integer_value(json_object_get(t, "width"));
        const char *url = json_string_value(json_object_get(t, "url"));
        if (!url || strlen(url) >= cap) continue; /* would silently truncate */
        int delta = w > target_width ? w - target_width : target_width - w;
        if (delta < best_delta) {
            best_delta = delta;
            copy_str(dst, cap, url);
        }
    }
}

static int video_thumbnail_width = 320;
void yt_set_thumbnail_width(int width) {
    if (width == 120 || width == 320 || width == 480) video_thumbnail_width = width;
}

static void pick_thumb(char *dst, size_t cap, json_t *thumbnail) {
    pick_image(dst, cap, thumbnail, 320);
}

/* First image URL anywhere in a subtree: any node carrying a "thumbnails" or
 * "sources" array. Channel tiles put the avatar under a key that varies with
 * the TV client version, so the specific lookup in fill_channel_tile() gets
 * this as a fallback instead of silently yielding no avatar at all — which is
 * exactly how every channel row came to draw an empty square (2026-08-28). */
static void find_image_width(char *dst, size_t cap, json_t *node, int width) {
    if (json_is_object(node)) {
        if (json_object_get(node, "thumbnails") ||
            json_object_get(node, "sources")) {
            pick_image(dst, cap, node, width);
            if (dst[0]) return;
        }
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            find_image_width(dst, cap, value, width);
            if (dst[0]) return;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) {
            find_image_width(dst, cap, value, width);
            if (dst[0]) return;
        }
    }
}

static void find_any_thumb(char *dst, size_t cap, json_t *node) {
    find_image_width(dst, cap, node, 320);
}

static void find_post_image(char *dst, size_t cap, json_t *node) {
    if (json_is_object(node)) {
        if (json_object_get(node, "thumbnails") || json_object_get(node, "sources")) {
            pick_image(dst, cap, node, 1280);
            if (dst[0]) return;
        }
        const char *key; json_t *child;
        json_object_foreach(node, key, child) {
            find_post_image(dst, cap, child);
            if (dst[0]) return;
        }
    } else if (json_is_array(node)) {
        size_t index; json_t *child;
        json_array_foreach(node, index, child) {
            find_post_image(dst, cap, child);
            if (dst[0]) return;
        }
    }
}

static void duration_from_overlays(char *dst, size_t cap, json_t *renderer) {
    dst[0] = '\0';
    json_t *overlays = json_object_get(renderer, "thumbnailOverlays");
    size_t i;
    json_t *ov;
    json_array_foreach(overlays, i, ov) {
        json_t *ts = json_object_get(ov, "thumbnailOverlayTimeStatusRenderer");
        if (!ts) continue;
        copy_text(dst, cap, json_object_get(ts, "text"));
        if (dst[0]) return;
    }
}

/* YouTube never returns a publication timestamp for list items — only a
 * localized relative age ("vor 3 Tagen", "3 days ago", "vor 1 Monat
 * gestreamt"). Convert the first "<number> <unit>" pair in `s` to minutes so
 * lists can be ordered newest-first. Leading view counts are skipped for
 * free: in "6.167 Aufrufe · vor 1 Monat" neither "6." nor "167 Aufrufe" is
 * followed by a unit word, so the scan walks on to "1 Monat". Returns -1 when
 * nothing matched (live streams: "12.345 Zuschauer", "LIVE"). */
static int age_minutes(const char *s) {
    /* Prefix stems, matched case-sensitively against the word after the
     * number, so every inflection matches ("Tagen", "days", "giorni"). The
     * loop takes the first match: a short stem must never precede a longer
     * one with a different meaning — the short ones here ("mes", "an",
     * "or") only ever prefix words of the same unit ("mese"/"meses",
     * "anno"/"ans", "ora"/"ore"). Every hl region.c offers has to be here,
     * or newest-first sorting silently becomes a no-op for that region. */
    static const struct { const char *word; int minutes; } units[] = {
        { "Sekunde", 0 },      { "second", 0 },
        { "Minute",  1 },      { "minute", 1 },
        { "Stunde",  60 },     { "hour",   60 },
        { "Tag",     1440 },   { "day",    1440 },
        { "Woche",   10080 },  { "week",   10080 },
        { "Monat",   43200 },  { "month",  43200 },
        { "Jahr",    525600 }, { "year",   525600 },
        /* fr: il y a 3 secondes / minutes / heures / jours / semaines /
         * mois / 2 ans / 1 an */
        { "seconde", 0 },      { "heure",  60 },     { "jour", 1440 },
        { "semaine", 10080 },  { "mois",   43200 },
        /* es: hace 3 segundos / minutos / horas / días / semanas / meses /
         * años */
        { "segundo", 0 },      { "minuto", 1 },      { "hora", 60 },
        { "d\xc3\xad" "a", 1440 } /* día; split: \xada would be one escape */, { "semana", 10080 },  { "mes",  43200 },
        { "a\xc3\xb1o", 525600 },
        /* it: 3 secondi / minuti / ore / giorni / settimane / mesi / anni fa */
        { "secondi", 0 },      { "minuti", 1 },      { "or",   60 },
        { "giorn",   1440 },   { "settiman", 10080 }, { "ann",  525600 },
        { "an",      525600 },
        /* pt (Brazil): há 3 segundos / minutos / horas / dias / semanas /
         * 1 mês / 5 meses / anos. segundo, minuto, hora, semana and mes are
         * the Spanish stems above; "an" covers ano/anos. Only the two words
         * Spanish spells differently are new. */
        { "dia",     1440 },   { "m\xc3\xaas", 43200 },
    };
    if (!s) return -1;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') continue;
        long n = 0;
        while (*p >= '0' && *p <= '9') { n = n * 10 + (*p - '0'); p++; }
        const char *w = p;
        for (;;) { /* skip thousands/decimal separators, spaces and NBSP */
            if (*w == ' ' || *w == '.' || *w == ',') { w++; continue; }
            if ((unsigned char)w[0] == 0xc2 && (unsigned char)w[1] == 0xa0) {
                w += 2;
                continue;
            }
            break;
        }
        for (size_t u = 0; u < sizeof units / sizeof *units; u++) {
            if (strncmp(w, units[u].word, strlen(units[u].word)) != 0) continue;
            long total = n * units[u].minutes;
            return total > INT_MAX ? INT_MAX : (int)total;
        }
        p--; /* the loop's p++ must not skip the char that ended the number */
    }
    return -1;
}

static const char *find_browse_channel_id(json_t *node); /* defined below */
static json_t *find_key(json_t *node, const char *key);

/* TV and Android can combine views and publication age into one string.
 * Preserve both server strings without displaying the date twice. */
static void split_publication(yt_video_t *v) {
    char *separator = strstr(v->views, "\xc2\xb7");
    int bytes = 2;
    if (!separator) { separator = strstr(v->views, "\xe2\x80\xa2"); bytes = 3; }
    if (!separator) return;
    const char *published = separator + bytes;
    while (*published == ' ') ++published;
    if (!v->published[0]) copy_str(v->published, sizeof v->published, published);
    while (separator > v->views && separator[-1] == ' ') --separator;
    *separator = 0;
}

static int ad_key(const char *key) {
    const char *keys[] = {"adSlotRenderer", "adSlotViewModel", "adPlacements", "adSlots",
        "playerAds", "adPlacementRenderer", "adRenderer", "displayAdRenderer",
        "promotedVideoRenderer", "promotedSparklesWebRenderer", "promotedSparklesTextSearchRenderer",
        "inFeedAdLayoutRenderer", "inFeedAdLayoutViewModel", "adLayoutRenderer",
        "compactPromotedVideoRenderer", "searchPyvRenderer", "carouselAdRenderer",
        "promotedVideo", "promotedSparklesWeb", "adBadgeRenderer", NULL};
    for (int i = 0; keys[i]; ++i) if (!strcmp(key, keys[i])) return 1;
    return 0;
}

static int ad_item(json_t *node) {
    if (json_object_get(node, "adInfo") || json_object_get(node, "adMetadata") ||
        json_is_true(json_object_get(node, "isAd")) || json_object_get(node, "adBadgeRenderer")) return 1;
    json_t *badges = json_object_get(node, "badges");
    const char *style = json_string_value(find_key(badges, "style"));
    if (style && (!strcmp(style, "BADGE_STYLE_TYPE_AD") || !strcmp(style, "BADGE_STYLE_TYPE_SPONSORED"))) return 1;
    const char *label = json_string_value(find_key(badges, "label"));
    return label && (!strcmp(label, "Sponsored") || !strcmp(label, "Ad") ||
        !strcmp(label, "\xe5\xbb\xa3\xe5\x91\x8a") || !strcmp(label, "\xe5\xb9\xbf\xe5\x91\x8a"));
}

static int broadcast_marker(json_t *node, int depth) {
    if (depth > 24) return YT_BROADCAST_NONE;
    int result = YT_BROADCAST_NONE;
    if (json_is_object(node)) {
        if (json_is_true(json_object_get(node, "isLive")) || json_is_true(json_object_get(node, "isLiveNow")))
            result = YT_BROADCAST_LIVE;
        const char *key; json_t *value;
        json_object_foreach(node, key, value) {
            const char *text = json_string_value(value);
            if (text && (!strcmp(key, "style") || !strcmp(key, "iconType") || !strcmp(key, "label") ||
                         !strcmp(key, "text") || !strcmp(key, "content"))) {
                if (strstr(text, "PREMIERE") || strstr(text, "Premiere") || strstr(text, "premiere") || strstr(text, "\xe9\xa6\x96\xe6\x92\xad"))
                    return YT_BROADCAST_PREMIERE;
                if (!strcmp(text, "LIVE") || !strcmp(text, "Live") || strstr(text, "LIVE_NOW")) result = YT_BROADCAST_LIVE;
            }
            int child = broadcast_marker(value, depth + 1);
            if (child == YT_BROADCAST_PREMIERE) return child;
            if (child == YT_BROADCAST_LIVE) result = child;
        }
    } else if (json_is_array(node)) {
        size_t index; json_t *child;
        json_array_foreach(node, index, child) {
            int marker = broadcast_marker(child, depth + 1);
            if (marker == YT_BROADCAST_PREMIERE) return marker;
            if (marker) result = marker;
        }
    }
    return result;
}

static void fill_video_kind(yt_video_t *video, json_t *node) {
    const char *url = json_string_value(find_key(node, "url"));
    const char *style = json_string_value(find_key(json_object_get(node, "thumbnailOverlays"), "style"));
    if (find_key(node, "reelWatchEndpoint") || (url && strstr(url, "/shorts/")) ||
        (style && !strcmp(style, "SHORTS")) || !strcmp(video->duration, "Shorts") ||
        !strcmp(video->duration, "SHORTS")) video->is_short = 1;
    // Broadcast badges and upcoming event data are renderer metadata. Do not
    // classify an ordinary video from words in its title or description.
    int marker = broadcast_marker(json_object_get(node, "badges"), 0);
    int overlay = broadcast_marker(json_object_get(node, "thumbnailOverlays"), 0);
    if (!marker) marker = overlay;
    if (!marker) marker = broadcast_marker(json_object_get(node, "contentImage"), 0);
    if (!marker) marker = broadcast_marker(json_object_get(node, "thumbnail"), 0);
    if (!marker) marker = broadcast_marker(json_object_get(node, "header"), 0);
    if (json_is_true(json_object_get(node, "isLiveNow")) && marker != YT_BROADCAST_PREMIERE) marker = YT_BROADCAST_LIVE;
    if (json_is_true(json_object_get(node, "isPremiere"))) marker = YT_BROADCAST_PREMIERE;
    json_t *event = json_object_get(node, "upcomingEventData");
    const int upcoming = event || json_is_true(json_object_get(node, "isUpcoming"));
    if (upcoming) {
        char published[YT_META_MAX];
        copy_text(published, sizeof published, json_object_get(node, "publishedTimeText"));
        if (broadcast_marker(event, 0) == YT_BROADCAST_PREMIERE || json_is_true(json_object_get(event, "isPremiere")) ||
            strstr(published, "Premiere") || strstr(published, "premiere") || strstr(published, "\xe9\xa6\x96\xe6\x92\xad"))
            marker = YT_BROADCAST_PREMIERE;
    }
    video->broadcast = upcoming ? (marker == YT_BROADCAST_PREMIERE ? YT_BROADCAST_UPCOMING_PREMIERE : YT_BROADCAST_UPCOMING) : marker;
}

static void fill_video(yt_video_t *v, json_t *r) {
    copy_str(v->video_id, sizeof v->video_id,
             json_string_value(json_object_get(r, "videoId")));
    json_t *title = json_object_get(r, "title");
    if (!title) title = json_object_get(r, "headline");
    copy_text(v->title, sizeof v->title, title);
    copy_text(v->channel, sizeof v->channel, json_object_get(r, "shortBylineText"));
    if (!v->channel[0])
        copy_text(v->channel, sizeof v->channel, json_object_get(r, "longBylineText"));
    if (!v->channel[0])
        copy_text(v->channel, sizeof v->channel, json_object_get(r, "ownerText"));
    copy_text(v->views, sizeof v->views, json_object_get(r, "shortViewCountText"));
    if (!v->views[0])
        copy_text(v->views, sizeof v->views, json_object_get(r, "viewCountText"));
    copy_text(v->duration, sizeof v->duration, json_object_get(r, "lengthText"));
    if (!v->duration[0])
        duration_from_overlays(v->duration, sizeof v->duration, r);
    pick_image(v->thumb_url, sizeof v->thumb_url, json_object_get(r, "thumbnail"), video_thumbnail_width);
    copy_text(v->published, sizeof v->published,
              json_object_get(r, "publishedTimeText"));
    split_publication(v);
    v->age_min = age_minutes(v->published[0] ? v->published : v->views);
    copy_str(v->channel_id, sizeof v->channel_id, find_browse_channel_id(r));
    yt_avatar_video(v->avatar_url, sizeof v->avatar_url, r);
    fill_video_kind(v, r);
}

/* Find the first "watchEndpoint"."videoId" inside a subtree. */
static const char *find_watch_video_id(json_t *node) {
    if (json_is_object(node)) {
        json_t *we = json_object_get(node, "watchEndpoint");
        if (we) {
            const char *id = json_string_value(json_object_get(we, "videoId"));
            if (id) return id;
        }
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            const char *id = find_watch_video_id(value);
            if (id) return id;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) {
            const char *id = find_watch_video_id(value);
            if (id) return id;
        }
    }
    return NULL;
}

/* Find the first "browseEndpoint"."browseId" that looks like a channel id
 * (starts with "UC") inside a subtree — used to resolve channel tiles. */
static const char *find_browse_channel_id(json_t *node) {
    if (json_is_object(node)) {
        json_t *be = json_object_get(node, "browseEndpoint");
        if (be) {
            const char *id = json_string_value(json_object_get(be, "browseId"));
            if (id && strncmp(id, "UC", 2) == 0) return id;
        }
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            const char *id = find_browse_channel_id(value);
            if (id) return id;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) {
            const char *id = find_browse_channel_id(value);
            if (id) return id;
        }
    }
    return NULL;
}

/* Depth-first search for the first object/array value stored under `key`,
 * anywhere in the tree. Used for one-off metadata that doesn't live at a
 * fixed, predictable depth (e.g. a channel page's title). */
static json_t *find_key(json_t *node, const char *key) {
    if (json_is_object(node)) {
        json_t *found = json_object_get(node, key);
        if (found) return found;
        const char *k;
        json_t *value;
        json_object_foreach(node, k, value) {
            found = find_key(value, key);
            if (found) return found;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) {
            json_t *found = find_key(value, key);
            if (found) return found;
        }
    }
    return NULL;
}

/* Android "element" item: videoWithContextData (used by /next related list). */
static void fill_video_with_context(yt_video_t *v, json_t *data, json_t *item_root) {
    fill_video_kind(v, item_root);
    json_t *vd = json_object_get(data, "videoData");
    json_t *lm = json_object_get(json_object_get(vd, "lockupMetadata"),
                                 "lockupMetadataViewModel");
    yt_avatar_video(v->avatar_url, sizeof v->avatar_url, lm);
    copy_str(v->channel_id, sizeof v->channel_id, find_browse_channel_id(lm));
    copy_str(v->title, sizeof v->title,
             json_string_value(json_object_get(json_object_get(lm, "title"), "content")));
    copy_str(v->duration, sizeof v->duration,
             json_string_value(json_object_get(json_object_get(vd, "thumbnail"),
                                               "timestampText")));
    /* metadata row: "Channel · 6,8 Mio. Aufrufe · vor 8 Monaten" */
    json_t *mrows = json_object_get(json_object_get(json_object_get(lm, "metadata"),
                                    "contentMetadataViewModel"), "metadataRows");
    size_t i;
    json_t *row;
    json_array_foreach(mrows, i, row) {
        json_t *parts = json_object_get(row, "metadataParts");
        if (!json_array_size(parts)) continue;
        const char *text = json_string_value(json_object_get(
            json_object_get(json_array_get(parts, 0), "text"), "content"));
        if (!text || !text[0]) continue;
        const char *dot = strstr(text, "\xc2\xb7"); /* "·" */
        if (dot && dot > text) {
            size_t n = (size_t)(dot - text);
            while (n && text[n - 1] == ' ') n--;
            if (n >= sizeof v->channel)
                n = utf8_fit(text, sizeof v->channel - 1);
            memcpy(v->channel, text, n);
            v->channel[n] = '\0';
            const char *rest = dot + 2;
            while (*rest == ' ') rest++;
            copy_str(v->views, sizeof v->views, rest);
        } else {
            copy_str(v->channel, sizeof v->channel, text);
        }
        break;
    }
    split_publication(v);
    v->age_min = age_minutes(v->published); /* set before both exits below */
    const char *id = find_watch_video_id(item_root);
    if (!id) { /* fall back to dragAndDropUrl */
        const char *url = json_string_value(json_object_get(vd, "dragAndDropUrl"));
        const char *p = url ? strstr(url, "v=") : NULL;
        if (p && strlen(p + 2) >= 11) {
            memcpy(v->video_id, p + 2, 11);
            v->video_id[11] = '\0';
        }
        return;
    }
    copy_str(v->video_id, sizeof v->video_id, id);
}

/* TVHTML5 item: tileRenderer (used by the TV UI's subscriptions feed). */
static void fill_tile(yt_video_t *v, json_t *tile) {
    const char *type = json_string_value(json_object_get(tile, "contentType"));
    if (type && strcmp(type, "TILE_CONTENT_TYPE_VIDEO") && strcmp(type, "TILE_CONTENT_TYPE_SHORTS")) return;
    copy_str(v->video_id, sizeof v->video_id, find_watch_video_id(tile));
    json_t *reel = find_key(tile, "reelWatchEndpoint");
    if (!v->video_id[0]) copy_str(v->video_id, sizeof v->video_id, json_string_value(json_object_get(reel, "videoId")));
    if (type && !strcmp(type, "TILE_CONTENT_TYPE_SHORTS")) v->is_short = 1;
    json_t *md = json_object_get(json_object_get(tile, "metadata"),
                                 "tileMetadataRenderer");
    copy_text(v->title, sizeof v->title, json_object_get(md, "title"));
    /* lines: usually [channel], [views · age] — items concatenated */
    json_t *lines = json_object_get(md, "lines");
    size_t li;
    json_t *line;
    json_array_foreach(lines, li, line) {
        char *dst = li == 0 ? v->channel : v->views;
        size_t cap = li == 0 ? sizeof v->channel : sizeof v->views;
        size_t used = 0;
        json_t *items = json_object_get(json_object_get(line, "lineRenderer"),
                                        "items");
        size_t ii;
        json_t *item;
        json_array_foreach(items, ii, item) {
            char part[96];
            copy_text(part, sizeof part,
                      json_object_get(json_object_get(item, "lineItemRenderer"),
                                      "text"));
            if (!part[0]) continue;
            size_t n = strlen(part);
            if (used && used + 1 < cap - 1) dst[used++] = ' ';
            if (n > cap - 1 - used) n = utf8_fit(part, cap - 1 - used);
            memcpy(dst + used, part, n);
            used += n;
        }
        dst[used] = '\0';
        if (li >= 1) break;
    }
    json_t *header = json_object_get(json_object_get(tile, "header"),
                                     "tileHeaderRenderer");
    duration_from_overlays(v->duration, sizeof v->duration, header);
    pick_image(v->thumb_url, sizeof v->thumb_url, json_object_get(header, "thumbnail"), video_thumbnail_width);
    split_publication(v);
    v->age_min = age_minutes(v->published);
    copy_str(v->channel_id, sizeof v->channel_id, find_browse_channel_id(tile));
    yt_avatar_video(v->avatar_url, sizeof v->avatar_url, md);
    fill_video_kind(v, tile);
}

/* TVHTML5 item: tileRenderer with contentType CHANNEL (subscribed-channels
 * list). Mirrors fill_tile()'s video case but for a channel target. */
static void fill_channel_tile(yt_channel_t *c, json_t *tile) {
    const char *type = json_string_value(json_object_get(tile, "contentType"));
    if (type && strcmp(type, "TILE_CONTENT_TYPE_CHANNEL") != 0) return;
    copy_str(c->channel_id, sizeof c->channel_id, find_browse_channel_id(tile));
    json_t *md = json_object_get(json_object_get(tile, "metadata"),
                                 "tileMetadataRenderer");
    copy_text(c->title, sizeof c->title, json_object_get(md, "title"));
    json_t *header = json_object_get(json_object_get(tile, "header"),
                                     "tileHeaderRenderer");
    pick_thumb(c->avatar_url, sizeof c->avatar_url,
              json_object_get(header, "thumbnail"));
    /* That one path was written by analogy to the video tile and never held
     * for real channel tiles, so every avatar came back empty. Fall back to
     * any image in the tile rather than showing a blank square. */
    if (!c->avatar_url[0])
        find_any_thumb(c->avatar_url, sizeof c->avatar_url, tile);
}

/* ANDROID search item: the Elements "compact_channel" component. Client 21.x
 * no longer emits channelRenderer at all — a channel result arrives as
 * elementRenderer > newElement > type > componentType > model >
 * compactChannelModel > compactChannelData (verified live 2026-08-28 against
 * queries "Lofi Girl", "podcast", "minecraft").
 *
 * Two shape traps, both hit in real responses:
 *  - the display name is a PLAIN STRING under "title", except on badged
 *    channels (verified artist), where "title" is absent and the name lives
 *    in "attributedTitle"."content". Neither is a runs/simpleText object, so
 *    copy_text() must not be used here.
 *  - the avatar array is spelled "sources", not "thumbnails", and mixes in
 *    url-less clientResource entries. pick_thumb() already handles both. */
static void fill_search_channel(yt_channel_t *c, json_t *data) {
    copy_str(c->channel_id, sizeof c->channel_id, find_browse_channel_id(data));
    const char *name = json_string_value(json_object_get(data, "title"));
    if (!name)
        name = json_string_value(json_object_get(
            json_object_get(data, "attributedTitle"), "content"));
    copy_str(c->title, sizeof c->title, name);
    pick_thumb(c->avatar_url, sizeof c->avatar_url,
               json_object_get(json_object_get(data, "avatar"), "image"));
    if (!c->avatar_url[0])
        find_any_thumb(c->avatar_url, sizeof c->avatar_url, data);
}

/* Depth-first walk collecting channel tiles and the first continuation
 * token. Mirrors walk() below but targets yt_channel_list_t. */
static int walk_channels(json_t *node, yt_channel_list_t *out, char *continuation,
                         const char *channel_id) {
    if (json_is_object(node)) {
        if (ad_item(node)) return 0;
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            if (ad_key(key) || ad_item(value)) continue;
            if (strcmp(key, "tileRenderer") == 0) {
                if (out && out->count < YT_LIST_MAX) {
                    yt_channel_t *c = &out->items[out->count];
                    memset(c, 0, sizeof *c);
                    fill_channel_tile(c, value);
                    if (c->channel_id[0] && c->title[0]) out->count++;
                } else if (channel_id) {
                    const char *type = json_string_value(json_object_get(value, "contentType"));
                    if (!type || !strcmp(type, "TILE_CONTENT_TYPE_CHANNEL")) {
                        const char *id = find_browse_channel_id(value);
                        if (id && !strcmp(id, channel_id)) return 1;
                    }
                }
                continue;
            }
            if (channel_id && (!strcmp(key, "channelRenderer") || !strcmp(key, "gridChannelRenderer"))) {
                const char *id = json_string_value(json_object_get(value, "channelId"));
                if (!id) id = find_browse_channel_id(value);
                if (id && !strcmp(id, channel_id)) return 1;
                continue;
            }
            if (!continuation[0]) {
                if (strcmp(key, "nextContinuationData") == 0) {
                    set_continuation(continuation, YT_CONTINUATION_MAX,
                                     json_string_value(json_object_get(
                                         value, "continuation")));
                } else if (strcmp(key, "continuationCommand") == 0) {
                    set_continuation(continuation, YT_CONTINUATION_MAX,
                                     json_string_value(json_object_get(
                                         value, "token")));
                }
            }
            if (walk_channels(value, out, continuation, channel_id)) return 1;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value)
            if (walk_channels(value, out, continuation, channel_id)) return 1;
    }
    return 0;
}

/* Depth-first walk collecting known video renderers and the first
 * continuation token, in document order. `chans` is optional: pass it to
 * also collect the channel results a search response carries, so one parsed
 * root yields both lists — re-parsing a ~1 MB body a second time would
 * double peak heap and parse time on the Vita for no gain. Pass NULL for
 * every non-search surface; behaviour is then unchanged. */
static void fill_channel_video(yt_video_list_t *list, json_t *renderer);
static void fill_channel_short(yt_video_list_t *list, json_t *renderer);

static void walk(json_t *node, yt_video_list_t *out, yt_channel_list_t *chans, int history) {
    if (json_is_object(node)) {
        if (ad_item(node)) return;
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            if (ad_key(key) || ad_item(value)) continue;
            if (!strcmp(key, "lockupViewModel")) {
                fill_channel_video(out, value);
                continue;
            }
            if (!strcmp(key, "shortsLockupViewModel") || !strcmp(key, "shortsLockupView")) {
                fill_channel_short(out, value);
                continue;
            }
            if (chans && chans->count < YT_LIST_MAX &&
                strcmp(key, "compactChannelData") == 0) {
                yt_channel_t *c = &chans->items[chans->count];
                memset(c, 0, sizeof *c);
                fill_search_channel(c, value);
                if (c->channel_id[0] && c->title[0]) chans->count++;
                continue; /* no videos nested inside a channel result */
            }
            if (out->count < YT_LIST_MAX && strcmp(key, "videoWithContextData") == 0) {
                yt_video_t *v = &out->items[out->count];
                memset(v, 0, sizeof *v);
                fill_video_with_context(v, value, node);
                if (v->video_id[0] && v->title[0]) out->count++;
                continue;
            }
            if (out->count < YT_LIST_MAX && strcmp(key, "tileRenderer") == 0) {
                yt_video_t *v = &out->items[out->count];
                memset(v, 0, sizeof *v);
                fill_tile(v, value);
                if (v->video_id[0] && v->title[0]) out->count++;
                continue;
            }
            if (out->count < YT_LIST_MAX &&
                (strcmp(key, "compactVideoRenderer") == 0 ||
                 strcmp(key, "videoWithContextRenderer") == 0 ||
                 strcmp(key, "videoRenderer") == 0 ||
                 strcmp(key, "gridVideoRenderer") == 0 ||
                 (history && (!strcmp(key, "playlistVideoRenderer") || !strcmp(key, "playlistPanelVideoRenderer"))) ||
                 strcmp(key, "reelItemRenderer") == 0)) {
                yt_video_t *v = &out->items[out->count];
                memset(v, 0, sizeof *v);
                fill_video(v, value);
                if (!strcmp(key, "reelItemRenderer")) v->is_short = 1;
                if (history && !v->video_id[0]) copy_str(v->video_id, sizeof v->video_id, find_watch_video_id(value));
                if (v->video_id[0] && v->title[0]) out->count++;
                continue; /* no nested videos inside a renderer */
            }
            if (!out->continuation[0]) {
                if (strcmp(key, "nextContinuationData") == 0) {
                    set_continuation(out->continuation,
                                     sizeof out->continuation,
                                     json_string_value(json_object_get(
                                         value, "continuation")));
                } else if (strcmp(key, "continuationCommand") == 0) {
                    set_continuation(out->continuation,
                                     sizeof out->continuation,
                                     json_string_value(json_object_get(
                                         value, "token")));
                } else if (history && !strcmp(key, "reloadContinuationData")) {
                    set_continuation(out->continuation, sizeof out->continuation,
                                     json_string_value(json_object_get(value, "continuation")));
                }
            }
            walk(value, out, chans, history);
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) walk(value, out, chans, history);
    }
}

void yt_sort_newest_first(yt_video_list_t *list) {
    /* Insertion sort, kept stable on purpose: the relative age is coarse
     * ("vor 1 Monat" spans a month), so items with an equal key must keep the
     * finer order YouTube returned them in. Unknown ages (-1) sink to the
     * end, also in their original order. */
    for (int a = 1; a < list->count; a++) {
        yt_video_t tmp = list->items[a];
        int key = tmp.age_min < 0 ? INT_MAX : tmp.age_min;
        int b = a - 1;
        while (b >= 0) {
            int other = list->items[b].age_min < 0 ? INT_MAX
                                                   : list->items[b].age_min;
            if (other <= key) break;
            list->items[b + 1] = list->items[b];
            b--;
        }
        list->items[b + 1] = tmp;
    }
}

int yt_filter_live_videos(yt_video_list_t *list) {
    int kept = 0;
    for (int i = 0; i < list->count; ++i)
        if (list->items[i].broadcast == YT_BROADCAST_LIVE || list->items[i].broadcast == YT_BROADCAST_PREMIERE)
            list->items[kept++] = list->items[i];
    list->count = kept;
    return kept;
}

static void walk_reels(json_t *node, yt_video_list_t *out, int depth) {
    if (depth > 40 || out->count >= YT_LIST_MAX) return;
    if (json_is_object(node)) {
        if (ad_item(node)) return;
        json_t *endpoint = json_object_get(node, "reelWatchEndpoint");
        const char *id = json_string_value(json_object_get(endpoint, "videoId"));
        if (id && strlen(id) == 11 && strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == 11) {
            int duplicate = 0;
            for (int i=0; i<out->count; ++i) if (!strcmp(out->items[i].video_id,id)) duplicate=1;
            if (!duplicate) {
                yt_video_t *video=&out->items[out->count++];
                fill_video(video,endpoint);
                video->is_short = 1;
                if (!video->title[0]) copy_str(video->title,sizeof video->title,"Shorts");
                const char *size = video_thumbnail_width == 120 ? "default" :
                    video_thumbnail_width == 480 ? "hqdefault" : "mqdefault";
                snprintf(video->thumb_url, sizeof video->thumb_url, "https://i.ytimg.com/vi/%s/%s.jpg", id, size);
            }
            return; /* Prefetched players/comments below this endpoint are not sequence entries. */
        }
        const char *key; json_t *value;
        json_object_foreach(node,key,value) {
            if (ad_key(key) || ad_item(value) || !strcmp(key,"trackingParams")) continue;
            if (!out->continuation[0] && !strcmp(key,"sequenceContinuation"))
                set_continuation(out->continuation,sizeof out->continuation,json_string_value(value));
            walk_reels(value,out,depth+1);
        }
    } else if (json_is_array(node)) {
        size_t i; json_t *value;
        json_array_foreach(node,i,value) walk_reels(value,out,depth+1);
    }
}
int yt_parse_shorts(const char *data, size_t len, yt_video_list_t *out) {
    memset(out,0,sizeof *out);
    json_error_t error;
    json_t *root=json_loadb(data,len,0,&error);
    if (!root || !json_is_object(root)) { json_decref(root); return -1; }
    json_t *entries=json_object_get(root,"entries");
    json_t *replacement=json_object_get(root,"replacementEndpoint");
    walk_reels(json_array_size(entries)>0 ? entries : replacement ? replacement : root,out,0);
    const char *sequence=json_string_value(json_object_get(root,"sequenceContinuation"));
    if (!sequence) sequence=json_string_value(json_object_get(json_object_get(
        json_object_get(root,"continuationEndpoint"),"continuationCommand"),"token"));
    if (sequence) set_continuation(out->continuation,sizeof out->continuation,sequence);
    json_decref(root);
    return out->count;
}

int yt_parse_video_list(const char *json, size_t len, yt_video_list_t *out) {
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk(root, out, NULL, 0);
    json_decref(root);
    return out->count;
}

int yt_parse_watch_history(const char *data, size_t len, yt_video_list_t *out) {
    memset(out, 0, sizeof *out);
    json_t *root = json_loadb(data, len, 0, NULL);
    if (!root) return -1;
    const char *sections[] = {"contents", "continuationContents", "onResponseReceivedActions", "onResponseReceivedEndpoints"};
    int parsed = 0;
    for (size_t i = 0; i < sizeof sections / sizeof sections[0]; ++i) {
        json_t *section = json_object_get(root, sections[i]);
        if (!section) continue;
        walk(section, out, NULL, 1);
        parsed = 1;
    }
    json_decref(root);
    return parsed ? out->count : -1;
}

static json_t *find_account(json_t *node, json_t **owner) {
    if (json_is_object(node)) {
        json_t *account = json_object_get(node, "accountItem");
        if (json_is_object(account)) {
            json_t *selected = json_object_get(account, "isSelected");
            if (json_is_true(selected)) return account;
            if (!selected && !*owner && json_object_get(account, "accountByline")) *owner = account;
        }
        const char *key;
        json_t *value;
        json_object_foreach(node, key, value) {
            json_t *found = find_account(value, owner);
            if (found) return found;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *value;
        json_array_foreach(node, i, value) {
            json_t *found = find_account(value, owner);
            if (found) return found;
        }
    }
    return NULL;
}

int yt_parse_account_profile(const char *data, size_t len, yt_account_profile_t *out) {
    memset(out, 0, sizeof *out);
    json_t *root = json_loadb(data, len, 0, NULL);
    if (!root) return -1;
    json_t *owner = NULL;
    json_t *account = find_account(json_object_get(root, "contents"), &owner);
    if (!account) account = owner;
    copy_text(out->name, sizeof out->name, json_object_get(account, "accountName"));
    copy_text(out->handle, sizeof out->handle, json_object_get(account, "channelHandle"));
    yt_avatar_pick(out->avatar, sizeof out->avatar, json_object_get(account, "accountPhoto"));
    const char *id = json_string_value(json_object_get(account, "channelId"));
    if (!id) id = json_string_value(json_object_get(find_key(account, "browseEndpoint"), "browseId"));
    if (id && !strncmp(id, "UC", 2) && strlen(id) == YT_CHANNEL_ID_LEN - 1)
        copy_str(out->channel_id, sizeof out->channel_id, id);
    json_decref(root);
    return out->name[0] ? 0 : -1;
}

static void fill_channel_profile(yt_channel_profile_t *p, json_t *root) {
    json_t *meta = json_object_get(json_object_get(root, "metadata"), "channelMetadataRenderer");
    json_t *header = json_object_get(root, "header");
    json_t *modern = find_key(header, "pageHeaderViewModel");
    json_t *legacy = json_object_get(header, "c4TabbedHeaderRenderer");
    copy_text(p->title, sizeof p->title, json_object_get(meta, "title"));
    if (!p->title[0]) copy_text(p->title, sizeof p->title, json_object_get(legacy, "title"));
    if (!p->title[0]) copy_text(p->title, sizeof p->title,
        json_object_get(find_key(json_object_get(modern, "title"), "dynamicTextViewModel"), "text"));
    copy_text(p->description, sizeof p->description, json_object_get(meta, "description"));
    copy_text(p->subscribers, sizeof p->subscribers, json_object_get(legacy, "subscriberCountText"));
    copy_text(p->videos, sizeof p->videos, json_object_get(legacy, "videosCountText"));
    yt_avatar_pick(p->avatar, sizeof p->avatar, json_object_get(meta, "avatar"));
    if (!p->avatar[0]) yt_avatar_pick(p->avatar, sizeof p->avatar, json_object_get(modern, "image"));
    if (!p->avatar[0]) yt_avatar_pick(p->avatar, sizeof p->avatar, json_object_get(legacy, "avatar"));
    char banner[YT_AVATAR_URL_MAX];
    json_t *modern_banner = find_key(json_object_get(modern, "banner"), "imageBannerViewModel");
    pick_image(banner, sizeof banner, json_object_get(modern_banner, "image"), 960);
    if (!banner[0]) pick_image(banner, sizeof banner, json_object_get(legacy, "banner"), 960);
    yt_avatar_url(p->banner, sizeof p->banner, banner);
    const char *vanity = json_string_value(json_object_get(meta, "vanityChannelUrl"));
    const char *handle = vanity ? strstr(vanity, "/@") : NULL;
    if (handle) copy_str(p->handle, sizeof p->handle, handle + 1);
    json_t *rows = find_key(json_object_get(modern, "metadata"), "metadataRows");
    size_t i, j;
    json_t *row, *part;
    json_array_foreach(rows, i, row) {
        json_array_foreach(json_object_get(row, "metadataParts"), j, part) {
            char value[YT_CHANNEL_MAX];
            copy_text(value, sizeof value, json_object_get(part, "text"));
            if (value[0] == '@')
                copy_str(p->handle, sizeof p->handle, value);
            else if (i == 1 && j == 0 && !p->subscribers[0])
                copy_str(p->subscribers, sizeof p->subscribers, value);
            else if (i == 1 && j == 1 && !p->videos[0])
                copy_str(p->videos, sizeof p->videos, value);
        }
    }
}

static int channel_tab_matches(json_t *renderer, int tab) {
    static const char *paths[] = {"/videos", "/shorts", "/playlists", "/posts"};
    static const char *titles[] = {"Videos", "Shorts", "Playlists", "Posts"};
    json_t *endpoint = json_object_get(renderer, "endpoint");
    const char *url = json_string_value(find_key(json_object_get(endpoint, "commandMetadata"), "url"));
    const char *title = json_string_value(json_object_get(renderer, "title"));
    if (url) {
        size_t end = strcspn(url, "?#");
        while (end && url[end - 1] == '/') --end;
        size_t start = end;
        while (start && url[start - 1] != '/') --start;
        if (start) --start;
        const size_t length = end - start;
        if ((length == strlen(paths[tab]) && !strncmp(url + start, paths[tab], length)) ||
            (tab == YT_CHANNEL_POSTS && length == sizeof "/community" - 1 && !strncmp(url + start, "/community", length))) return 1;
    }
    if (tab == YT_CHANNEL_PLAYLISTS) {
        const char *identifier = json_string_value(json_object_get(renderer, "tabIdentifier"));
        const char *params = json_string_value(find_key(json_object_get(endpoint, "browseEndpoint"), "params"));
        const char prefix[] = "EglwbGF5bGlzdH";
        if ((identifier && !strcmp(identifier, "playlists")) ||
            (params && !strncmp(params, prefix, sizeof prefix - 1))) return 1;
    }
    return title && (!strcmp(title, titles[tab]) || (tab == YT_CHANNEL_POSTS && !strcmp(title, "Community")));
}

static int channel_id_chars(const char *id, size_t max) {
    return id && id[0] && strlen(id) < max &&
        strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == strlen(id);
}

static void fill_channel_video(yt_video_list_t *list, json_t *renderer) {
    if (list->count == YT_LIST_MAX) return;
    const char *type = json_string_value(json_object_get(renderer, "contentType"));
    const char *id = json_string_value(json_object_get(renderer, "contentId"));
    if (!type || strcmp(type, "LOCKUP_CONTENT_TYPE_VIDEO") ||
        !channel_id_chars(id, YT_VIDEO_ID_LEN) || strlen(id) != YT_VIDEO_ID_LEN - 1) return;
    json_t *meta = find_key(json_object_get(renderer, "metadata"), "lockupMetadataViewModel");
    yt_video_t *video = &list->items[list->count];
    memset(video, 0, sizeof *video);
    copy_text(video->title, sizeof video->title, json_object_get(meta, "title"));
    if (!video->title[0]) return;
    copy_str(video->video_id, sizeof video->video_id, id);
    json_t *rows = find_key(json_object_get(meta, "metadata"), "metadataRows");
    if (json_array_size(rows) > 1) {
        json_t *byline = json_object_get(json_array_get(rows, 0), "metadataParts");
        copy_text(video->channel, sizeof video->channel, json_object_get(json_array_get(byline, 0), "text"));
    }
    copy_str(video->channel_id, sizeof video->channel_id, find_browse_channel_id(meta));
    yt_avatar_video(video->avatar_url, sizeof video->avatar_url, meta);
    json_t *last = json_array_size(rows) ? json_array_get(rows, json_array_size(rows) - 1) : NULL;
    json_t *parts = json_object_get(last, "metadataParts");
    copy_text(video->views, sizeof video->views, json_object_get(json_array_get(parts, 0), "text"));
    copy_text(video->published, sizeof video->published, json_object_get(json_array_get(parts, 1), "text"));
    json_t *image = json_object_get(renderer, "contentImage");
    find_image_width(video->thumb_url, sizeof video->thumb_url, image, video_thumbnail_width);
    copy_text(video->duration, sizeof video->duration,
        json_object_get(find_key(image, "thumbnailBadgeViewModel"), "text"));
    video->is_short = find_key(renderer, "reelWatchEndpoint") != NULL;
    fill_video_kind(video, renderer);
    video->age_min = age_minutes(video->published);
    ++list->count;
}

static void fill_channel_short(yt_video_list_t *list, json_t *renderer) {
    if (list->count == YT_LIST_MAX) return;
    yt_video_t *v = &list->items[list->count];
    json_t *endpoint = find_key(renderer, "reelWatchEndpoint");
    const char *id = json_string_value(json_object_get(endpoint, "videoId"));
    if (!id) id = json_string_value(json_object_get(renderer, "videoId"));
    if (!channel_id_chars(id, YT_VIDEO_ID_LEN) || strlen(id) != YT_VIDEO_ID_LEN - 1) return;
    json_t *overlay = json_object_get(renderer, "overlayMetadata");
    if (!overlay) overlay = find_key(renderer, "shortsLockupMetadataViewModel");
    copy_text(v->title, sizeof v->title, json_object_get(overlay, "primaryText"));
    if (!v->title[0]) copy_text(v->title, sizeof v->title, json_object_get(renderer, "headline"));
    if (!v->title[0]) copy_str(v->title, sizeof v->title, "Shorts");
    copy_text(v->views, sizeof v->views, json_object_get(overlay, "secondaryText"));
    if (!v->views[0]) copy_text(v->views, sizeof v->views, json_object_get(renderer, "viewCountText"));
    find_image_width(v->thumb_url, sizeof v->thumb_url, json_object_get(renderer, "thumbnail"), video_thumbnail_width);
    copy_str(v->video_id, sizeof v->video_id, id);
    v->age_min = -1;
    v->is_short = 1;
    list->count++;
}

static int fill_playlist_row(yt_channel_row_t *row, json_t *node) {
    const char *id = json_string_value(json_object_get(node, "playlistId"));
    if (!id) id = json_string_value(json_object_get(node, "contentId"));
    const char *type = json_string_value(json_object_get(node, "contentType"));
    if (type && strcmp(type, "LOCKUP_CONTENT_TYPE_PLAYLIST") && strcmp(type, "TILE_CONTENT_TYPE_PLAYLIST") &&
        strcmp(type, "LOCKUP_CONTENT_TYPE_ALBUM") && strcmp(type, "LOCKUP_CONTENT_TYPE_PODCAST")) return 0;
    if (!id) id = json_string_value(json_object_get(find_key(node, "watchEndpoint"), "playlistId"));
    if (!id) {
        const char *browse = json_string_value(json_object_get(find_key(node, "browseEndpoint"), "browseId"));
        if (browse && !strncmp(browse, "VL", 2)) id = browse;
    }
    if (id && !strncmp(id, "VL", 2)) id += 2;
    if (!channel_id_chars(id, sizeof row->playlist_id)) return 0;
    copy_str(row->playlist_id, sizeof row->playlist_id, id);
    json_t *metadata = find_key(json_object_get(node, "metadata"), "lockupMetadataViewModel");
    if (!metadata) metadata = find_key(json_object_get(node, "metadata"), "tileMetadataRenderer");
    copy_text(row->text, sizeof row->text, json_object_get(metadata ? metadata : node, "title"));
    copy_text(row->meta, sizeof row->meta, json_object_get(node, "videoCountText"));
    if (!row->meta[0]) copy_text(row->meta, sizeof row->meta, json_object_get(node, "videoCountShortText"));
    json_t *image = json_object_get(node, "contentImage");
    if (!row->meta[0]) copy_text(row->meta, sizeof row->meta,
        json_object_get(find_key(image, "thumbnailBadgeViewModel"), "text"));
    find_any_thumb(row->image, sizeof row->image, image);
    if (!row->image[0]) find_any_thumb(row->image, sizeof row->image, json_object_get(node, "thumbnail"));
    if (!row->image[0]) find_any_thumb(row->image, sizeof row->image, json_object_get(node, "thumbnailRenderer"));
    if (!row->image[0]) find_any_thumb(row->image, sizeof row->image, json_object_get(node, "header"));
    if (!row->image[0]) find_any_thumb(row->image, sizeof row->image, node);
    if (!row->image[0]) {
        const char *video = find_watch_video_id(node);
        if (channel_id_chars(video, YT_VIDEO_ID_LEN) && strlen(video) == YT_VIDEO_ID_LEN - 1)
            snprintf(row->image, sizeof row->image, "https://i.ytimg.com/vi/%s/mqdefault.jpg", video);
    }
    if (!row->text[0]) copy_str(row->text, sizeof row->text, "Playlist");
    return 1;
}

static void fill_channel_row(yt_channel_page_t *page, json_t *node, int tab) {
    if (page->count == YT_CHANNEL_ROWS_MAX) return;
    yt_channel_row_t *row = &page->rows[page->count];
    memset(row, 0, sizeof *row);
    if (tab == YT_CHANNEL_PLAYLISTS) {
        if (!fill_playlist_row(row, node)) return;
        for (int i = 0; i < page->count; ++i)
            if (!strcmp(page->rows[i].playlist_id, row->playlist_id)) return;
    } else {
        json_t *text = json_object_get(node, "contentText");
        if (!text) text = json_object_get(node, "text");
        copy_text(row->text, sizeof row->text, text);
        copy_text(row->meta, sizeof row->meta, json_object_get(node, "publishedTimeText"));
        if (!row->meta[0]) copy_text(row->meta, sizeof row->meta, json_object_get(node, "publishedTime"));
        find_any_thumb(row->image, sizeof row->image, json_object_get(node, "backstageAttachment"));
        if (!row->image[0]) find_any_thumb(row->image, sizeof row->image, json_object_get(node, "attachment"));
        find_post_image(row->image_full, sizeof row->image_full, json_object_get(node, "backstageAttachment"));
        if (!row->image_full[0]) find_post_image(row->image_full, sizeof row->image_full, json_object_get(node, "attachment"));
    }
    if (row->text[0] || row->image[0]) ++page->count;
}

static void walk_channel_tab(json_t *node, int tab, yt_video_list_t *videos, yt_channel_page_t *page) {
    if (json_is_object(node)) {
        if (ad_item(node)) return;
        const char *key;
        json_t *child;
        json_object_foreach(node, key, child) {
            if (ad_key(key) || ad_item(child)) continue;
            if ((tab == YT_CHANNEL_VIDEOS || tab == YT_CHANNEL_PLAYLIST) && !strcmp(key, "lockupViewModel"))
                fill_channel_video(videos, child);
            else if ((tab == YT_CHANNEL_SHORTS || tab == YT_CHANNEL_PLAYLIST) &&
                (!strcmp(key, "shortsLockupViewModel") || !strcmp(key, "shortsLockupView") || !strcmp(key, "reelItemRenderer")))
                fill_channel_short(videos, child);
            else if (tab == YT_CHANNEL_PLAYLISTS && (!strcmp(key, "lockupViewModel") ||
                !strcmp(key, "playlistRenderer") || !strcmp(key, "gridPlaylistRenderer") ||
                !strcmp(key, "compactPlaylistRenderer")))
                fill_channel_row(page, child, tab);
            else if (tab == YT_CHANNEL_PLAYLISTS && !strcmp(key, "tileRenderer")) {
                const char *type = json_string_value(json_object_get(child, "contentType"));
                const char *id = json_string_value(json_object_get(child, "contentId"));
                if ((type && !strcmp(type, "TILE_CONTENT_TYPE_PLAYLIST")) ||
                    (!type && id && (!strncmp(id, "VL", 2) || !strncmp(id, "PL", 2))))
                    fill_channel_row(page, child, tab);
            }
            else if (tab == YT_CHANNEL_POSTS && (!strcmp(key, "backstagePostRenderer") ||
                !strcmp(key, "postRenderer") || !strcmp(key, "postViewModel")))
                fill_channel_row(page, child, tab);
            else if ((tab == YT_CHANNEL_VIDEOS && (!strcmp(key, "videoRenderer") || !strcmp(key, "gridVideoRenderer"))) ||
                (tab == YT_CHANNEL_PLAYLIST && (!strcmp(key, "playlistVideoRenderer") || !strcmp(key, "playlistPanelVideoRenderer") ||
                    !strcmp(key, "tileRenderer") || !strcmp(key, "videoRenderer")))) {
                if (videos->count < YT_LIST_MAX) {
                    yt_video_t *video = &videos->items[videos->count];
                    memset(video, 0, sizeof *video);
                    if (!strcmp(key, "tileRenderer")) fill_tile(video, child);
                    else fill_video(video, child);
                    if (video->title[0] && video->video_id[0]) ++videos->count;
                }
            } else if (!strcmp(key, "continuationItemRenderer")) {
                const char *token = json_string_value(find_key(find_key(child, "continuationCommand"), "token"));
                if (!videos->continuation[0]) set_continuation(videos->continuation, sizeof videos->continuation, token);
            } else if (!strcmp(key, "nextContinuationData")) {
                if (!videos->continuation[0]) set_continuation(videos->continuation, sizeof videos->continuation,
                    json_string_value(json_object_get(child, "continuation")));
            } else walk_channel_tab(child, tab, videos, page);
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *child;
        json_array_foreach(node, i, child) walk_channel_tab(child, tab, videos, page);
    }
}

int yt_parse_channel_tab(const char *data, size_t len, int tab, int continuation,
                         yt_video_list_t *videos, yt_channel_page_t *page) {
    memset(videos, 0, sizeof *videos);
    memset(page, 0, sizeof *page);
    json_t *root = json_loadb(data, len, 0, NULL);
    if (!json_is_object(root)) { json_decref(root); return -1; }
    json_t *contents = root;
    if (!continuation && tab == YT_CHANNEL_PLAYLIST) {
        contents = json_object_get(root, "contents");
    } else if (!continuation) {
        fill_channel_profile(&page->profile, root);
        if (!page->profile.title[0]) { json_decref(root); return -1; }
        contents = NULL;
        json_t *primary = json_object_get(root, "contents");
        json_t *tabs = find_key(primary, "tabs");
        int playlist_tab_present = 0, playlist_tab_selected = 0;
        size_t i;
        json_t *entry;
        json_array_foreach(tabs, i, entry) {
            json_t *renderer = json_object_get(entry, "tabRenderer");
            for (int kind = YT_CHANNEL_VIDEOS; kind < YT_CHANNEL_INFO; ++kind) {
                if (!channel_tab_matches(renderer, kind)) continue;
                if (kind == YT_CHANNEL_PLAYLISTS) {
                    playlist_tab_present = 1;
                    playlist_tab_selected = json_is_true(json_object_get(renderer, "selected"));
                }
                json_t *browse = json_object_get(json_object_get(renderer, "endpoint"), "browseEndpoint");
                set_continuation(page->profile.params[kind], sizeof page->profile.params[kind],
                    json_string_value(json_object_get(browse, "params")));
                if (kind == tab && json_is_true(json_object_get(renderer, "selected")))
                    contents = json_object_get(renderer, "content");
                break;
            }
        }
        if (tab == YT_CHANNEL_PLAYLISTS) {
            if (!json_is_array(tabs)) contents = primary;
            else if (playlist_tab_present && !playlist_tab_selected) { json_decref(root); return -1; }
        }
    }
    if (tab != YT_CHANNEL_INFO) walk_channel_tab(contents, tab, videos, page);
    json_decref(root);
    return 0;
}

int yt_parse_saved_playlists(const char *data, size_t len, int continuation,
                             yt_video_list_t *cursor, yt_channel_page_t *page) {
    memset(cursor, 0, sizeof *cursor);
    memset(page, 0, sizeof *page);
    json_t *root = json_loadb(data, len, 0, NULL);
    json_t *contents = continuation ? root : json_object_get(root, "contents");
    int ret = (json_is_object(contents) || json_is_array(contents)) ? 0 : -1;
    if (!ret) walk_channel_tab(contents, YT_CHANNEL_PLAYLISTS, cursor, page);
    json_decref(root);
    return ret;
}

static void search_channel(yt_search_page_t *page, json_t *node, int compact) {
    if (page->channel_count == YT_LIST_MAX) return;
    yt_search_channel_t *result = &page->channels[page->channel_count];
    memset(result, 0, sizeof *result);
    yt_channel_t *channel = &result->channel;
    if (compact) fill_search_channel(channel, node);
    else {
        const char *id = json_string_value(json_object_get(node, "channelId"));
        if (!id) id = json_string_value(json_object_get(node, "contentId"));
        if (!id) id = find_browse_channel_id(node);
        copy_str(channel->channel_id, sizeof channel->channel_id, id);
        json_t *meta = find_key(json_object_get(node, "metadata"), "lockupMetadataViewModel");
        copy_text(channel->title, sizeof channel->title, json_object_get(meta ? meta : node, "title"));
        find_any_thumb(channel->avatar_url, sizeof channel->avatar_url,
            json_object_get(node, "thumbnail"));
        if (!channel->avatar_url[0]) find_any_thumb(channel->avatar_url, sizeof channel->avatar_url,
            json_object_get(node, "contentImage"));
    }
    if (strlen(channel->channel_id) != YT_CHANNEL_ID_LEN - 1 ||
        strncmp(channel->channel_id, "UC", 2) || !channel->title[0]) return;
    for (int i = 0; i < page->channel_count; ++i)
        if (!strcmp(page->channels[i].channel.channel_id, channel->channel_id)) return;
    copy_text(result->handle, sizeof result->handle, json_object_get(node, "handleText"));
    copy_text(result->subscribers, sizeof result->subscribers, json_object_get(node, "subscriberCountText"));
    copy_text(result->videos, sizeof result->videos, json_object_get(node, "videoCountText"));
    if (result->subscribers[0] == '@') {
        copy_str(result->handle, sizeof result->handle, result->subscribers);
        result->subscribers[0] = 0;
        copy_str(result->subscribers, sizeof result->subscribers, result->videos);
        result->videos[0] = 0;
    }
    const char *url = json_string_value(find_key(json_object_get(node, "navigationEndpoint"), "canonicalBaseUrl"));
    if (!url) url = json_string_value(find_key(json_object_get(node, "navigationEndpoint"), "url"));
    if (!result->handle[0] && url) {
        const char *handle = strstr(url, "/@");
        if (handle) copy_str(result->handle, sizeof result->handle, handle + 1);
    }
    ++page->channel_count;
}

static void walk_search_results(json_t *node, yt_search_page_t *page, unsigned depth) {
    if (depth > 40) return;
    if (json_is_array(node)) {
        size_t i;
        json_t *child;
        json_array_foreach(node, i, child) walk_search_results(child, page, depth + 1);
        return;
    }
    if (!json_is_object(node)) return;
    if (ad_item(node)) return;
    const char *key;
    json_t *child;
    json_object_foreach(node, key, child) {
        if (ad_key(key) || ad_item(child) || !strcmp(key, "menu") ||
            !strcmp(key, "secondaryContents") || !strcmp(key, "frameworkUpdates")) continue;
        const char *type = json_string_value(json_object_get(child, "contentType"));
        if (!strcmp(key, "channelRenderer") || !strcmp(key, "compactChannelData") ||
            (!strcmp(key, "lockupViewModel") && type && !strcmp(type, "LOCKUP_CONTENT_TYPE_CHANNEL"))) {
            search_channel(page, child, !strcmp(key, "compactChannelData"));
            continue;
        }
        if (!strcmp(key, "continuationItemRenderer") || !strcmp(key, "nextContinuationData")) {
            const char *token = !strcmp(key, "nextContinuationData") ?
                json_string_value(json_object_get(child, "continuation")) :
                json_string_value(find_key(find_key(child, "continuationCommand"), "token"));
            if (!page->videos.continuation[0])
                set_continuation(page->videos.continuation, sizeof page->videos.continuation, token);
            continue;
        }
        const int playlist = !strcmp(key, "playlistRenderer") || !strcmp(key, "compactPlaylistRenderer") ||
            !strcmp(key, "gridPlaylistRenderer") || (!strcmp(key, "lockupViewModel") && type &&
            (!strcmp(type, "LOCKUP_CONTENT_TYPE_PLAYLIST") || !strcmp(type, "LOCKUP_CONTENT_TYPE_ALBUM") ||
             !strcmp(type, "LOCKUP_CONTENT_TYPE_PODCAST")));
        const int modern_short = !strcmp(key, "shortsLockupViewModel") || !strcmp(key, "shortsLockupView");
        const int classic_video = !strcmp(key, "videoRenderer") || !strcmp(key, "compactVideoRenderer") ||
            !strcmp(key, "gridVideoRenderer") || !strcmp(key, "videoWithContextRenderer") || !strcmp(key, "reelItemRenderer");
        const int modern_video = !strcmp(key, "lockupViewModel") && type && !strcmp(type, "LOCKUP_CONTENT_TYPE_VIDEO");
        const int android_video = !strcmp(key, "videoWithContextData");
        if (playlist || modern_short || classic_video || modern_video || android_video) {
            if (page->videos.count == YT_LIST_MAX) continue;
            const int index = page->videos.count;
            yt_video_t *video = &page->videos.items[index];
            memset(video, 0, sizeof *video);
            if (playlist) {
                yt_channel_row_t row = {0};
                if (!fill_playlist_row(&row, child)) continue;
                copy_str(page->playlist_ids[index], sizeof page->playlist_ids[index], row.playlist_id);
                copy_str(video->title, sizeof video->title, row.text);
                copy_str(video->thumb_url, sizeof video->thumb_url, row.image);
                copy_str(video->duration, sizeof video->duration, row.meta);
                copy_text(video->channel, sizeof video->channel, json_object_get(child, "shortBylineText"));
                if (!video->channel[0]) copy_text(video->channel, sizeof video->channel, json_object_get(child, "longBylineText"));
                video->age_min = -1;
                ++page->videos.count;
            } else if (modern_short) fill_channel_short(&page->videos, child);
            else if (modern_video) fill_channel_video(&page->videos, child);
            else {
                if (android_video) fill_video_with_context(video, child, node);
                else fill_video(video, child);
                if (!strcmp(key, "reelItemRenderer")) video->is_short = 1;
                if (video->title[0] && strlen(video->video_id) == YT_VIDEO_ID_LEN - 1) ++page->videos.count;
            }
            if (page->videos.count == index) continue;
            if (!playlist) {
                copy_str(video->channel_id, sizeof video->channel_id, find_browse_channel_id(child));
                yt_avatar_video(video->avatar_url, sizeof video->avatar_url, child);
            }
            for (int i = 0; i < index; ++i) {
                const int duplicate = playlist ? !strcmp(page->playlist_ids[i], page->playlist_ids[index]) :
                    !page->playlist_ids[i][0] && !strcmp(page->videos.items[i].video_id, video->video_id);
                if (duplicate) {
                    --page->videos.count;
                    page->playlist_ids[index][0] = 0;
                    break;
                }
            }
            continue;
        }
        walk_search_results(child, page, depth + 1);
    }
}

int yt_parse_search_results(const char *data, size_t len, yt_search_page_t *out) {
    memset(out, 0, sizeof *out);
    json_t *root = json_loadb(data, len, 0, NULL);
    if (!json_is_object(root) || json_object_get(root, "error")) { json_decref(root); return -1; }
    json_t *contents = json_object_get(root, "contents");
    if (contents) walk_search_results(contents, out, 0);
    else {
        walk_search_results(json_object_get(root, "onResponseReceivedCommands"), out, 0);
        walk_search_results(json_object_get(root, "onResponseReceivedActions"), out, 0);
        walk_search_results(json_object_get(root, "onResponseReceivedEndpoints"), out, 0);
        walk_search_results(json_object_get(root, "continuationContents"), out, 0);
    }
    json_decref(root);
    return out->videos.count + out->channel_count;
}

double yt_search_subscriber_count(const char *text) {
    if (!text) return 0;
    const unsigned char *start = (const unsigned char *)text;
    while (*start == ' ') ++start;
    if (!isdigit(*start)) return 0;
    const unsigned char *end = start;
    while (*end) {
        if (isdigit(*end) || *end == '.' || *end == ',' || *end == '\'' || *end == ' ') ++end;
        else if (end[0] == 0xc2 && end[1] == 0xa0) end += 2;
        else if (end[0] == 0xe2 && end[1] == 0x80 && end[2] == 0xaf) end += 3;
        else break;
    }
    double scale = 1;
    if (*end == 'K' || *end == 'k' || !strncmp((const char *)end, "Tsd", 3)) scale = 1e3;
    else if (*end == 'M' || *end == 'm') scale = 1e6;
    else if (*end == 'B' || *end == 'b') scale = 1e9;
    else if (!strncmp((const char *)end, "\xe8\x90\xac", 3) || !strncmp((const char *)end, "\xe4\xb8\x87", 3)) scale = 1e4;
    else if (!strncmp((const char *)end, "\xe5\x84\x84", 3) || !strncmp((const char *)end, "\xe4\xba\xbf", 3)) scale = 1e8;
    // Abbreviated counts use decimal commas in some locales. Full counts use
    // separators for thousands, so 10,001 and 1,49K retain their meanings.
    const unsigned char *decimal = NULL;
    if (scale != 1)
        for (const unsigned char *p = start; p < end; ++p)
            if (*p == '.' || *p == ',') decimal = p;
    char number[48];
    size_t used = 0;
    for (const unsigned char *p = start; p < end && used + 1 < sizeof number; ++p) {
        if (isdigit(*p)) number[used++] = (char)*p;
        else if (p == decimal) number[used++] = '.';
    }
    number[used] = 0;
    return strtod(number, NULL) * scale;
}

int yt_parse_search(const char *json, size_t len, yt_video_list_t *out,
                    yt_channel_list_t *out_channels) {
    memset(out, 0, sizeof *out);
    if (out_channels) memset(out_channels, 0, sizeof *out_channels);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk(root, out, out_channels, 0);
    /* out_channels->continuation is deliberately left empty: a search page
     * carries one continuation token for the whole page (already stored in
     * out->continuation) and continuing it returns videos, not channels. */
    json_decref(root);
    return out->count;
}

int yt_parse_channel_list(const char *json, size_t len, yt_channel_list_t *out) {
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk_channels(root, out, out->continuation, NULL);
    json_decref(root);
    return out->count;
}

static int subscription_response_valid(json_t *root) {
    json_t *context = json_object_get(root, "responseContext");
    json_t *web = json_object_get(context, "mainAppWebResponseContext");
    return json_is_object(root) && !json_object_get(root, "error") &&
        !json_is_true(json_object_get(web, "loggedOut"));
}

static int notification_icon(const char *icon) {
    if (!icon) return YT_NOTIFY_UNKNOWN;
    if (!strcmp(icon, "NOTIFICATIONS_ACTIVE") || !strcmp(icon, "NOTIFICATIONS_ALL")) return YT_NOTIFY_ALL;
    if (!strcmp(icon, "NOTIFICATIONS_OFF")) return YT_NOTIFY_NONE;
    // The TV renderer uses NONE for the outline bell. OFF is the crossed bell.
    if (!strcmp(icon, "NOTIFICATIONS") || !strcmp(icon, "NOTIFICATIONS_NONE") ||
        !strcmp(icon, "NOTIFICATIONS_PERSONALIZED")) return YT_NOTIFY_PERSONALIZED;
    return YT_NOTIFY_UNKNOWN;
}

static int64_t notification_id(json_t *value) {
    if (json_is_integer(value)) return json_integer_value(value);
    const char *id = json_string_value(value);
    if (!id || !isdigit((unsigned char)*id)) return -1;
    char *end;
    int64_t result = strtoll(id, &end, 10);
    return *end ? -1 : result;
}

static int notification_selection(json_t *renderer) {
    json_t *toggle = find_key(renderer, "subscriptionNotificationToggleButtonRenderer");
    if (!toggle) toggle = find_key(renderer, "notificationPreferenceToggleButtonRenderer");
    int64_t current = notification_id(json_object_get(toggle, "currentStateId"));
    json_t *states = json_object_get(toggle, "states");
    size_t i;
    json_t *state;
    json_array_foreach(states, i, state) {
        if (current < 0 || notification_id(json_object_get(state, "stateId")) != current) continue;
        json_t *button = find_key(state, "buttonRenderer");
        return notification_icon(json_string_value(find_key(button ? button : state, "iconType")));
    }
    const char *preference = json_string_value(find_key(renderer, "currentNotificationPreference"));
    if (preference) {
        if (!strcmp(preference, "ALL")) return YT_NOTIFY_ALL;
        if (!strcmp(preference, "NONE")) return YT_NOTIFY_NONE;
        if (!strcmp(preference, "PERSONALIZED") || !strcmp(preference, "DEFAULT")) return YT_NOTIFY_PERSONALIZED;
    }
    return YT_NOTIFY_UNKNOWN;
}

static int find_subscription_state(json_t *node, const char *channel_id, int *notification, unsigned depth) {
    if (depth > 64) return YT_SUBSCRIPTION_UNKNOWN;
    if (json_is_object(node)) {
        const char *key;
        json_t *child;
        json_object_foreach(node, key, child) {
            if (!strcmp(key, "subscribeButtonRenderer") || !strcmp(key, "subscriptionButtonViewModel") ||
                !strcmp(key, "subscriptionStateEntity")) {
                const char *id = json_string_value(json_object_get(child, "channelId"));
                if (!id) id = json_string_value(json_array_get(find_key(child, "channelIds"), 0));
                json_t *subscribed = json_object_get(child, "subscribed");
                if (!subscribed) subscribed = json_object_get(child, "isSubscribed");
                if (id && !strcmp(id, channel_id) && json_is_boolean(subscribed)) {
                    if (notification && json_is_true(subscribed)) *notification = notification_selection(child);
                    return json_is_true(subscribed) ? YT_SUBSCRIPTION_ACTIVE : YT_SUBSCRIPTION_INACTIVE;
                }
            }
            if (strstr(key, "Endpoint") || !strcmp(key, "onTap")) continue;
            int state = find_subscription_state(child, channel_id, notification, depth + 1);
            if (state != YT_SUBSCRIPTION_UNKNOWN) return state;
        }
    } else if (json_is_array(node)) {
        size_t i;
        json_t *child;
        json_array_foreach(node, i, child) {
            int state = find_subscription_state(child, channel_id, notification, depth + 1);
            if (state != YT_SUBSCRIPTION_UNKNOWN) return state;
        }
    }
    return YT_SUBSCRIPTION_UNKNOWN;
}

int yt_parse_subscription_state(const char *data, size_t len, const char *channel_id) {
    return yt_parse_subscription_details(data, len, channel_id, NULL);
}

int yt_parse_subscription_details(const char *data, size_t len, const char *channel_id, int *notification) {
    json_t *root = json_loadb(data, len, 0, NULL);
    int state = YT_SUBSCRIPTION_UNKNOWN;
    if (notification) *notification = YT_NOTIFY_UNKNOWN;
    if (subscription_response_valid(root)) {
        state = find_subscription_state(json_object_get(root, "header"), channel_id, notification, 0);
        if (state == YT_SUBSCRIPTION_UNKNOWN) state = find_subscription_state(root, channel_id, notification, 0);
    }
    json_decref(root);
    return state;
}

int yt_parse_subscription_page(const char *data, size_t len, const char *channel_id,
                               char continuation[YT_CONTINUATION_MAX]) {
    continuation[0] = 0;
    json_t *root = json_loadb(data, len, 0, NULL);
    int found = -1;
    if (subscription_response_valid(root) &&
        (json_object_get(root, "contents") || json_object_get(root, "continuationContents") ||
         json_object_get(root, "onResponseReceivedActions") || json_object_get(root, "onResponseReceivedEndpoints")))
        found = walk_channels(root, NULL, continuation, channel_id);
    json_decref(root);
    return found;
}

int yt_parse_channel_page(const char *json, size_t len, yt_video_list_t *out,
                          char *out_title, size_t title_cap) {
    memset(out, 0, sizeof *out);
    if (out_title && title_cap) out_title[0] = '\0';
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk(root, out, NULL, 0);
    if (out_title && title_cap) {
        json_t *header = find_key(root, "channelHeaderRenderer");
        copy_text(out_title, title_cap, json_object_get(header, "title"));
    }
    json_decref(root);
    return out->count;
}

int yt_parse_player(const char *json, size_t len, yt_stream_t *out) {
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;

    json_t *ps = json_object_get(root, "playabilityStatus");
    copy_str(out->playability, sizeof out->playability,
             json_string_value(json_object_get(ps, "status")));
    copy_text(out->reason, sizeof out->reason, json_object_get(ps, "reason"));
    if (!out->reason[0])
        copy_str(out->reason, sizeof out->reason,
                 json_string_value(json_object_get(ps, "reason")));

    json_t *vd = json_object_get(root, "videoDetails");
    copy_str(out->video_id, sizeof out->video_id,
             json_string_value(json_object_get(vd, "videoId")));
    copy_str(out->title, sizeof out->title,
             json_string_value(json_object_get(vd, "title")));
    copy_str(out->channel, sizeof out->channel,
             json_string_value(json_object_get(vd, "author")));
    const char *lensec = json_string_value(json_object_get(vd, "lengthSeconds"));
    if (lensec) out->length_seconds = atoi(lensec);
    json_t *broadcast = find_key(json_object_get(root, "microformat"), "liveBroadcastDetails");
    out->is_live = json_is_true(json_object_get(vd, "isLive")) ||
        json_is_true(json_object_get(broadcast, "isLiveNow"));
    out->is_upcoming = json_is_true(json_object_get(vd, "isUpcoming")) ||
        (find_key(ps, "liveStreamabilityRenderer") && !strcmp(out->playability, "LIVE_STREAM_OFFLINE"));
    out->is_premiere = json_is_true(json_object_get(vd, "isPremiere")) ||
        json_is_true(json_object_get(broadcast, "isPremiere"));
    if (out->is_upcoming) out->is_live = 0;

    /* Progressive (muxed video+audio) formats: streamingData.formats[].
     * Collect every usable one instead of assuming itag 18 — this stays
     * correct if YouTube ever serves a higher-res progressive stream for a
     * given video again. Ciphered formats (no plain "url") are skipped: we
     * have no JS runtime on the Vita to run YouTube's signature descrambler. */
    json_t *sd = json_object_get(root, "streamingData");
    /* A live stream never has one of those, and its HLS manifest is the only
     * thing that can be played — so it is taken from THIS response rather
     * than resolved again: this client's live manifest is the muxed,
     * short-window one that hls.c reloads, and it is already here. */
    if (out->is_live)
        copy_str(out->hls_manifest, sizeof out->hls_manifest,
                 json_string_value(json_object_get(sd, "hlsManifestUrl")));
    out->is_dvr = out->is_live && json_is_true(json_object_get(vd, "isLiveDvrEnabled"));
    if (out->is_dvr)
        copy_str(out->dash_manifest, sizeof out->dash_manifest,
                 json_string_value(json_object_get(sd, "dashManifestUrl")));
    json_t *formats = json_object_get(sd, "formats");
    size_t i;
    json_t *f;
    json_array_foreach(formats, i, f) {
        if (out->format_count >= YT_FORMATS_MAX) break;
        const char *url = json_string_value(json_object_get(f, "url"));
        if (!url) continue;
        const char *mime = json_string_value(json_object_get(f, "mimeType"));
        if (mime && strncmp(mime, "video/mp4", 9) != 0) continue;
        yt_format_t *fmt = &out->formats[out->format_count];
        fmt->itag = (int)json_integer_value(json_object_get(f, "itag"));
        fmt->width = (int)json_integer_value(json_object_get(f, "width"));
        fmt->height = (int)json_integer_value(json_object_get(f, "height"));
        fmt->fps = (int)json_integer_value(json_object_get(f, "fps"));
        const char *cl = json_string_value(json_object_get(f, "contentLength"));
        fmt->content_length = cl ? atoll(cl) : 0;
        copy_str(fmt->url, sizeof fmt->url, url);
        out->format_count++;
    }
    /* Sort descending by height so formats[0] is the best default quality. */
    for (int a = 1; a < out->format_count; a++) {
        yt_format_t tmp = out->formats[a];
        int b = a - 1;
        while (b >= 0 && out->formats[b].height < tmp.height) {
            out->formats[b + 1] = out->formats[b];
            b--;
        }
        out->formats[b + 1] = tmp;
    }
    out->selected = 0;
    json_decref(root);
    return 0;
}
