/* GPL-3.0-only. WEB owner, publication date, view count and description. */
#include "yt/watch_details.h"
#include "yt/avatar.h"
#include "yt/video_actions.h"
#include "yt/region.h"
#include "net/http.h"
#include <jansson.h>
#include <stdlib.h>
#include <string.h>
static const char *str(json_t *v) { const char *s = json_string_value(v); return s ? s : ""; }
static int copy(char *out, size_t cap, const char *s) {
    size_t n = strlen(s), kept = n < cap ? n : cap - 1;
    if (kept < n) while (kept && ((unsigned char)s[kept] & 0xc0) == 0x80) --kept;
    memcpy(out, s, kept); out[kept] = 0; return kept < n;
}
static int text(json_t *v, char *out, size_t cap) {
    const char *s = json_is_string(v) ? str(v) : str(json_object_get(v, "simpleText"));
    if (!*s) s = str(json_object_get(v, "content"));
    if (*s) return copy(out, cap, s);
    size_t i; json_t *run;
    json_array_foreach(json_object_get(v, "runs"), i, run) {
        size_t used = strlen(out);
        if (text(json_object_get(run, "text"), out + used, cap - used)) return 1;
    }
    return 0;
}
static json_t *find(json_t *v, const char *name, unsigned depth) {
    if (!v || depth > 48) return NULL;
    if (json_is_object(v)) {
        json_t *hit = json_object_get(v, name); if (hit) return hit;
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "secondaryResults") || !strcmp(key, "engagementPanels") ||
                !strcmp(key, "frameworkUpdates") || !strcmp(key, "navigationEndpoint") ||
                !strcmp(key, "commandRuns")) continue;
            hit = find(child, name, depth + 1); if (hit) return hit;
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) { json_t *hit = find(child, name, depth + 1); if (hit) return hit; }
    }
    return NULL;
}
int yt_watch_details_parse(const char *data, size_t size, yt_watch_details_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    json_t *root = json_loadb(data, size, 0, NULL);
    if (!json_is_object(root) || json_object_get(root, "error")) { json_decref(root); return -1; }
    json_t *primary = find(root, "videoPrimaryInfoRenderer", 0);
    json_t *secondary = find(root, "videoSecondaryInfoRenderer", 0);
    json_t *owner = find(root, "videoOwnerRenderer", 0);
    if (!primary && !secondary && !owner) { json_decref(root); return -1; }
    json_t *count = json_object_get(json_object_get(primary, "viewCount"), "videoViewCountRenderer");
    text(json_object_get(primary,"title"),out->title,sizeof out->title);
    json_t *comments=find(root,"commentsEntryPointHeaderRenderer",0);
    text(json_object_get(comments,"commentCount"),out->comments,sizeof out->comments);
    if (!out->comments[0]) {
        comments=find(root,"commentsHeaderRenderer",0);
        text(json_object_get(comments,"countText"),out->comments,sizeof out->comments);
    }
    text(json_object_get(count, "viewCount"), out->views, sizeof out->views);
    text(json_object_get(primary, "dateText"), out->published, sizeof out->published);
    if (!out->published[0]) text(json_object_get(primary, "relativeDateText"), out->published, sizeof out->published);
    text(json_object_get(owner, "subscriberCountText"), out->subscribers, sizeof out->subscribers);
    text(json_object_get(owner, "title"), out->channel, sizeof out->channel);
    const char *id = str(json_object_get(json_object_get(json_object_get(owner, "navigationEndpoint"), "browseEndpoint"), "browseId"));
    if (strlen(id) == 24 && !strncmp(id, "UC", 2)) copy(out->channel_id, sizeof out->channel_id, id);
    yt_avatar_owner(out->avatar_url, sizeof out->avatar_url, root);
    json_t *description = json_object_get(secondary, "attributedDescription");
    if (!description) description = json_object_get(secondary, "description");
    out->truncated = text(description, out->description, sizeof out->description);
    json_decref(root); return 0;
}
int yt_watch_details_get(const char *id, volatile int *cancel, yt_watch_details_t *out) {
    if (!out || !yt_video_id_valid(id)) return -1;
    memset(out, 0, sizeof *out);
    json_t *body = json_pack("{s:{s:{s:s,s:s,s:s,s:s}},s:s}", "context", "client",
        "clientName", "WEB", "clientVersion", "2.20250101", "hl", yt_region_hl(), "gl", yt_region_gl(), "videoId", id);
    char *raw = body ? json_dumps(body, JSON_COMPACT) : NULL; json_decref(body);
    if (!raw) return -1;
    const char *headers[] = {"X-Youtube-Client-Name: 1", "X-Youtube-Client-Version: 2.20250101",
        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64)", NULL};
    http_buf_t buf = {0}; long status = 0;
    int ret = http_post("https://www.youtube.com/youtubei/v1/next?prettyPrint=false", "application/json", raw,
        strlen(raw), headers, cancel, &buf, &status);
    free(raw);
    if (!ret && status == 200 && !(cancel && *cancel)) ret = yt_watch_details_parse(buf.data, buf.len, out);
    else ret = -1;
    http_buf_free(&buf); return ret;
}
