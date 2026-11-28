/* GPL-3.0-only. Pure schema/format helpers shared by feed and comment parsers. */
#include "yt/avatar.h"
#include <jansson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *str(json_t *v) { const char *s = json_string_value(v); return s ? s : ""; }
int yt_avatar_url(char *out, size_t cap, const char *url) {
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!url || !*url) return 0;
    char normalized[YT_AVATAR_URL_MAX];
    if (!strncmp(url, "//", 2)) {
        if (strlen(url) + 6 >= sizeof normalized) return 0;
        snprintf(normalized, sizeof normalized, "https:%s", url); url = normalized;
    }
    if (strncmp(url, "https://", 8) || strlen(url) >= cap) return 0;
    const char *host = url + 8, *end = strchr(host, '/');
    if (!end || end == host || memchr(host, '@', end - host) || memchr(host, ':', end - host)) return 0;
    static const char *domains[] = {"ggpht.com", "googleusercontent.com", "gstatic.com", "ytimg.com"};
    size_t n = (size_t)(end - host); int allowed = 0;
    for (unsigned i = 0; i < sizeof domains / sizeof *domains; ++i) {
        size_t d = strlen(domains[i]);
        if (n >= d && !memcmp(end - d, domains[i], d) && (n == d || end[-(int)d - 1] == '.')) allowed = 1;
    }
    if (!allowed || strpbrk(url, "\r\n\t ")) return 0;
    memcpy(out, url, strlen(url) + 1); return 1;
}
static void pick(char *out, size_t cap, json_t *v, unsigned depth, int *best) {
    if (!v || depth > 16) return;
    if (json_is_object(v)) {
        const char *url = str(json_object_get(v, "url"));
        if (*url) {
            char normalized[YT_AVATAR_URL_MAX];
            int w = (int)json_integer_value(json_object_get(v, "width"));
            int delta = w > 88 ? w - 88 : 88 - w;
            if (delta < *best && yt_avatar_url(normalized, sizeof normalized, url) && strlen(normalized) < cap) {
                memcpy(out, normalized, strlen(normalized) + 1); *best = delta;
            }
        }
        const char *keys[] = {"thumbnails", "sources", "image", "avatarViewModel", "avatar", "decoratedAvatarViewModel", "avatarStackViewModel", "avatars"};
        for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i) pick(out, cap, json_object_get(v, keys[i]), depth + 1, best);
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) pick(out, cap, child, depth + 1, best);
    }
}
int yt_avatar_resize(char *url, size_t cap, unsigned px) {
    if (!url || !cap || !px) return 0;
    /* Google image URLs end in "=s<size>[-options]" (ggpht/googleusercontent). */
    const char *host = !strncmp(url, "https://", 8) ? url + 8 : NULL;
    const char *path = host ? strchr(host, '/') : NULL;
    if (!path) return 0;
    char *option = strrchr(url, '=');
    if (!option || option < path || option[1] != 's' || option[2] < '0' || option[2] > '9') return 0;
    char *digits_end = option + 2;
    while (*digits_end >= '0' && *digits_end <= '9') ++digits_end;
    if (*digits_end && *digits_end != '-') return 0;
    char rest[YT_AVATAR_URL_MAX];
    snprintf(rest, sizeof rest, "%s", digits_end);
    const size_t prefix = (size_t)(option - url) + 2;
    char size[16];
    const int n = snprintf(size, sizeof size, "%u", px);
    if (prefix + (size_t)n + strlen(rest) + 1 > cap) return 0;
    memcpy(url + prefix, size, (size_t)n);
    memcpy(url + prefix + n, rest, strlen(rest) + 1);
    return 1;
}
void yt_avatar_pick(char *out, size_t cap, json_t *image) {
    if (!out || !cap) return;
    out[0] = 0; int best = 1 << 30; pick(out, cap, image, 0, &best);
    /* Only a large size on offer (a channel header's 900px avatar): ask the
     * server for the size we draw. Avatars over 512px are rejected on decode.
     * Never enlarge: smaller sizes (comments' s48) stay as offered. */
    const char *option = out[0] ? strrchr(out, '=') : NULL;
    if (option && option[1] == 's' && option[2] >= '0' && option[2] <= '9' && atoi(option + 2) > 176)
        yt_avatar_resize(out, cap, 88);
}
static void video(char *out, size_t cap, json_t *v, unsigned depth) {
    if (!v || depth > 20 || out[0]) return;
    if (json_is_object(v)) {
        const char *names[] = {"channelThumbnail", "channelThumbnailWithLinkRenderer", "avatar", "avatarViewModel", "decoratedAvatarViewModel", "avatarStackViewModel"};
        for (unsigned i = 0; i < sizeof names / sizeof *names && !out[0]; ++i) {
            json_t *candidate = json_object_get(v, names[i]);
            if (candidate) {
                yt_avatar_pick(out, cap, candidate);
                if (!out[0]) yt_avatar_pick(out, cap, json_object_get(candidate, "thumbnail"));
            }
        }
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "context") || !strcmp(key, "navigationEndpoint") || !strcmp(key, "onTap") ||
                !strcmp(key, "command") || !strcmp(key, "secondaryResults")) continue;
            video(out, cap, child, depth + 1);
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) video(out, cap, child, depth + 1);
    }
}
void yt_avatar_video(char *out, size_t cap, json_t *renderer) { out[0] = 0; video(out, cap, renderer, 0); }
static void owner(char *out, size_t cap, json_t *v, unsigned depth) {
    if (!v || depth > 32 || out[0]) return;
    if (json_is_object(v)) {
        json_t *r = json_object_get(v, "videoOwnerRenderer");
        if (r) yt_avatar_pick(out, cap, json_object_get(r, "thumbnail"));
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "secondaryResults") || !strcmp(key, "engagementPanels") ||
                !strcmp(key, "frameworkUpdates") || !strcmp(key, "navigationEndpoint")) continue;
            owner(out, cap, child, depth + 1);
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) owner(out, cap, child, depth + 1);
    }
}
void yt_avatar_owner(char *out, size_t cap, json_t *root) { out[0] = 0; owner(out, cap, root, 0); }
int yt_image_valid(const void *data, size_t size, unsigned max_dimension) {
    const uint8_t *p = data;
    if (!p || size < 4 || size > 256 * 1024) return 0;
    if (size >= 33 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8) && !memcmp(p + 12, "IHDR", 4)) {
        unsigned w = (unsigned)p[16] << 24 | (unsigned)p[17] << 16 | (unsigned)p[18] << 8 | p[19];
        unsigned h = (unsigned)p[20] << 24 | (unsigned)p[21] << 16 | (unsigned)p[22] << 8 | p[23];
        return w > 0 && h > 0 && w <= max_dimension && h <= max_dimension;
    }
    if (p[0] != 0xff || p[1] != 0xd8) return 0;
    size_t i = 2;
    while (i + 3 < size) {
        if (p[i++] != 0xff) return 0;
        while (i < size && p[i] == 0xff) ++i;
        if (i >= size) return 0;
        unsigned marker = p[i++];
        if (marker == 0xda || marker == 0xd9 || i + 2 > size) return 0;
        unsigned n = p[i] << 8 | p[i + 1];
        if (n < 2 || i + n > size) return 0;
        if (marker == 0xc0 || marker == 0xc1 || marker == 0xc2) {
            if (n < 8) return 0;
            unsigned w = p[i + 5] << 8 | p[i + 6], h = p[i + 3] << 8 | p[i + 4];
            return w > 0 && h > 0 && w <= max_dimension && h <= max_dimension;
        }
        i += n;
    }
    return 0;
}

int yt_avatar_image_valid(const void *data, size_t size) {
    return yt_image_valid(data, size, 512);
}
