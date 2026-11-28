/* GPL-3.0-only. Uses the same TV OAuth identity as subscriptions. */
#include "yt/video_actions.h"
#include "ui/strings.h"
#include "yt/oauth.h"
#include "yt/region.h"
#include "net/http.h"
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TV_VERSION "7.20250120.19.00"
static char last_error[192];
static struct { char id[YT_VIDEO_ID_LEN]; time_t until;
    char likes[YT_META_MAX], dislikes[YT_META_MAX]; } counts_cache[16];
static unsigned counts_slot;
static time_t counts_backoff;
const char *yt_video_actions_error(void) { return last_error; }
int yt_video_id_valid(const char *id) {
    if (!id || strlen(id) != 11) return 0;
    for (int i = 0; i < 11; ++i) {
        unsigned char c = id[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}
static const char *str(json_t *v) { const char *s = json_string_value(v); return s ? s : ""; }
static int parse_rating(const char *s) {
    if (!strcmp(s, "like") || !strcmp(s, "LIKE")) return YT_RATING_LIKE;
    if (!strcmp(s, "dislike") || !strcmp(s, "DISLIKE")) return YT_RATING_DISLIKE;
    if (!strcmp(s, "none") || !strcmp(s, "INDIFFERENT")) return YT_RATING_NONE;
    return -1;
}
static void count_label(json_int_t n, char *out, size_t size) {
    if (n >= 1000000000) snprintf(out, size, "%.1fB", n / 1000000000.0);
    else if (n >= 1000000) snprintf(out, size, "%.1fM", n / 1000000.0);
    else if (n >= 1000) snprintf(out, size, "%.1fK", n / 1000.0);
    else snprintf(out, size, "%lld", (long long)n);
}
static void public_counts(const char *id, volatile int *cancel, yt_video_actions_t *out) {
    time_t now = time(NULL);
    for (unsigned i = 0; i < 16; ++i) {
        if (strcmp(counts_cache[i].id, id) || counts_cache[i].until <= now) continue;
        if (counts_cache[i].likes[0]) snprintf(out->likes, sizeof out->likes, "%s", counts_cache[i].likes);
        snprintf(out->dislikes, sizeof out->dislikes, "%s", counts_cache[i].dislikes);
        return;
    }
    if (now < counts_backoff || (cancel && *cancel)) return;
    char url[128]; snprintf(url, sizeof url, "https://returnyoutubedislikeapi.com/votes?videoId=%s", id);
    /* Public video ID only. Never forward Google authorization to RYD. */
    http_buf_t buf = {0}; long status = 0;
    int ret = http_get(url, NULL, cancel, &buf, &status);
    json_t *root = !ret && status == 200 ? json_loadb(buf.data, buf.len, 0, NULL) : NULL;
    json_t *likes = json_object_get(root, "likes"), *dislikes = json_object_get(root, "dislikes");
    const char *response_id = str(json_object_get(root, "id"));
    int valid = json_is_integer(likes) && json_is_integer(dislikes) &&
        json_integer_value(likes) >= 0 && json_integer_value(dislikes) >= 0 &&
        (!*response_id || !strcmp(response_id, id));
    if (!(cancel && *cancel)) {
        unsigned i = counts_slot++ % 16;
        memset(&counts_cache[i], 0, sizeof counts_cache[i]);
        snprintf(counts_cache[i].id, sizeof counts_cache[i].id, "%s", id);
        counts_cache[i].until = now + (valid ? 600 : 60);
        if (valid) {
            count_label(json_integer_value(likes), out->likes, sizeof out->likes);
            count_label(json_integer_value(dislikes), out->dislikes, sizeof out->dislikes);
            snprintf(counts_cache[i].likes, sizeof counts_cache[i].likes, "%s", out->likes);
            snprintf(counts_cache[i].dislikes, sizeof counts_cache[i].dislikes, "%s", out->dislikes);
        } else counts_backoff = now + (status == 429 ? 900 : 30);
    }
    json_decref(root); http_buf_free(&buf);
}
static void text(json_t *v, char *out, size_t cap) {
    const char *s = json_is_string(v) ? str(v) : str(json_object_get(v, "simpleText"));
    if (*s) { snprintf(out, cap, "%s", s); return; }
    json_t *runs = json_object_get(v, "runs"), *r; size_t i, n = 0;
    json_array_foreach(runs, i, r) {
        s = str(json_object_get(r, "text"));
        if (n < cap - 1) n += snprintf(out + n, cap - n, "%s", s);
    }
}
/* Skip recommendations and command payloads: a command's LIKE is an action,
 * never evidence that this viewer already liked the video. */
static void metadata(json_t *v, int kind, int depth, yt_video_actions_t *out) {
    if (!v || depth > 64) return;
    if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) metadata(child, kind, depth + 1, out);
    } else if (json_is_object(v)) {
        json_t *status = json_object_get(v, "likeStatus");
        int rating = parse_rating(str(status));
        if (rating >= 0) { out->rating = rating; out->rating_known = 1; }
        json_t *toggled = json_object_get(v, "isToggled");
        int button = kind;
        if (json_is_boolean(toggled) && !button) {
            json_t *ep = json_object_get(json_object_get(v, "defaultServiceEndpoint"), "likeEndpoint");
            button = parse_rating(str(json_object_get(ep, "status")));
        }
        if (button > 0 && json_is_boolean(toggled)) {
            if (!out->rating_known) { out->rating_known = 1; out->rating = YT_RATING_NONE; }
            if (json_is_true(toggled)) out->rating = button;
        }
        if (button == YT_RATING_LIKE && !out->likes[0]) {
            text(json_object_get(v, "defaultText"), out->likes, sizeof out->likes);
            if (!out->likes[0]) text(json_object_get(v, "title"), out->likes, sizeof out->likes);
            if (!out->likes[0]) text(json_object_get(v, "likeCount"), out->likes, sizeof out->likes);
        }
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "secondaryResults") || !strcmp(key, "continuationContents") ||
                !strcmp(key, "engagementPanels") || strstr(key, "Endpoint") ||
                !strcmp(key, "command") || !strcmp(key, "commands") ||
                !strcmp(key, "onTap") || !strcmp(key, "onToggledTap")) continue;
            int next = kind;
            if (!strcmp(key, "likeButton") || !strcmp(key, "likeButtonViewModel") ||
                !strcmp(key, "likeButtonRenderer")) next = YT_RATING_LIKE;
            if (!strcmp(key, "dislikeButton") || !strcmp(key, "dislikeButtonViewModel")) next = YT_RATING_DISLIKE;
            metadata(child, next, depth + 1, out);
        }
    }
}
static json_t *payload(const char *id, int target) {
    json_t *body = json_pack("{s:{s:{s:s,s:s,s:s,s:s}}}", "context", "client",
        "clientName", "TVHTML5", "clientVersion", TV_VERSION,
        "hl", yt_region_hl(), "gl", yt_region_gl());
    if (!body) return NULL;
    if (target) json_object_set_new(body, "target", json_pack("{s:s}", "videoId", id));
    else json_object_set_new(body, "videoId", json_string(id));
    return body;
}
static int post(const char *endpoint, json_t *body, const char *auth,
                volatile int *cancel, http_buf_t *buf, long *status) {
    if (!body) return -1;
    char *raw = json_dumps(body, JSON_COMPACT); json_decref(body);
    if (!raw) return -1;
    char url[160];
    snprintf(url, sizeof url, "https://www.youtube.com/youtubei/v1/%s?prettyPrint=false", endpoint);
    const char *headers[] = {"X-Youtube-Client-Name: 7", "X-Youtube-Client-Version: " TV_VERSION,
        "User-Agent: Mozilla/5.0 (ChromiumStylePlatform) Cobalt/Version", auth, NULL};
    int ret = http_post(url, "application/json", raw, strlen(raw), headers, cancel, buf, status);
    free(raw); return ret;
}
int yt_video_actions_get(const char *id, volatile int *cancel, yt_video_actions_t *out) {
    if (!out || !yt_video_id_valid(id)) return -1;
    memset(out, 0, sizeof *out); last_error[0] = 0;
    const char *auth = yt_oauth_logged_in() ? yt_oauth_authorization(cancel) : NULL;
    http_buf_t buf = {0}; long status = 0;
    int ret = post("next", payload(id, 0), auth, cancel, &buf, &status);
    if (!ret && status == 200) {
        json_t *root = json_loadb(buf.data, buf.len, 0, NULL);
        metadata(root, 0, 0, out); json_decref(root);
    }
    http_buf_free(&buf);
    if (!auth) { out->rating = 0; out->rating_known = 0; public_counts(id, cancel, out); return 0; }
    if (cancel && *cancel) return -1;
    /* Prefer the authoritative per-user value over TV button view models. */
    char url[160]; snprintf(url, sizeof url,
        "https://www.googleapis.com/youtube/v3/videos/getRating?id=%s", id);
    const char *headers[] = {auth, NULL}; status = 0;
    ret = http_get(url, headers, cancel, &buf, &status);
    if (!ret && status == 200) {
        json_t *root = json_loadb(buf.data, buf.len, 0, NULL), *item; size_t i;
        json_t *items = json_object_get(root, "items");
        json_array_foreach(items, i, item) {
            if (strcmp(str(json_object_get(item, "videoId")), id)) continue;
            int rating = parse_rating(str(json_object_get(item, "rating")));
            if (rating >= 0) { out->rating = rating; out->rating_known = 1; }
        }
        json_decref(root);
    }
    http_buf_free(&buf);
    public_counts(id, cancel, out);
    return cancel && *cancel ? -1 : 0; /* Metadata is optional, playback is independent. */
}
int yt_video_rate(const char *id, int rating, volatile int *cancel) {
    last_error[0] = 0;
    if (!yt_video_id_valid(id) || rating < 0 || rating > YT_RATING_DISLIKE) return -1;
    const char *auth = yt_oauth_logged_in() ? yt_oauth_authorization(cancel) : NULL;
    if (!auth) { snprintf(last_error, sizeof last_error, "%s", vt_str(S_ERR_RATE_SIGNIN)); return -1; }
    static const char *endpoints[] = {"like/removelike", "like/like", "like/dislike"};
    http_buf_t buf = {0}; long status = 0;
    int ret = post(endpoints[rating], payload(id, 1), auth, cancel, &buf, &status);
    json_t *root = ret == 0 && status == 200 ? json_loadb(buf.data, buf.len, 0, NULL) : NULL;
    int ok = json_is_object(root) && !json_object_get(root, "error");
    json_decref(root); http_buf_free(&buf);
    if (ok) return 0;
    if (cancel && *cancel) return -1;
    /* Same fallback as the UWP reference, with this account's token only. */
    const char *values[] = {"none", "like", "dislike"}; char url[192];
    snprintf(url, sizeof url, "https://www.googleapis.com/youtube/v3/videos/rate?id=%s&rating=%s", id, values[rating]);
    const char *headers[] = {auth, NULL}; status = 0;
    ret = http_post(url, "application/json", "", 0, headers, cancel, &buf, &status);
    http_buf_free(&buf);
    if (!ret && status == 204) return 0;
    snprintf(last_error, sizeof last_error, vt_str(S_ERR_RATE_HTTP), status);
    return -1;
}
