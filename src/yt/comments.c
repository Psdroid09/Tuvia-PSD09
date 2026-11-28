/* GPL-3.0-only. WEB tokens stay in WEB context, including reply branches. */
#include "yt/comments.h"
#include "ui/strings.h"
#include "yt/avatar.h"
#include "yt/video_actions.h"
#include "yt/region.h"
#include "net/http.h"
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WEB_VERSION "2.20250101"
static char error[192], visitor[1024];
const char *yt_comments_error(void) { return error; }
static const char *str(json_t *v) { const char *s = json_string_value(v); return s ? s : ""; }
static void copy(char *out, size_t cap, const char *s) {
    size_t used = 0;
    if (!s) s = "";
    size_t remaining = strlen(s);
    while (*s) {
        unsigned char c = (unsigned char)*s;
        size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        if (used + n >= cap || remaining < n) break;
        memcpy(out + used, s, n); used += n; s += n; remaining -= n;
    }
    out[used] = 0;
}
static void text(json_t *v, char *out, size_t cap) {
    const char *s = json_is_string(v) ? str(v) : str(json_object_get(v, "simpleText"));
    if (!*s) s = str(json_object_get(v, "content"));
    if (*s) { copy(out, cap, s); return; }
    if (json_is_integer(v)) { snprintf(out, cap, "%lld", (long long)json_integer_value(v)); return; }
    json_t *runs = json_object_get(v, "runs"), *run; size_t i;
    json_array_foreach(runs, i, run) {
        size_t used = strlen(out);
        if (used + 1 < cap) copy(out + used, cap - used, str(json_object_get(run, "text")));
    }
}
static json_t *find(json_t *v, const char *name, unsigned depth) {
    if (!v || depth > 60) return NULL;
    if (json_is_object(v)) {
        json_t *direct = json_object_get(v, name);
        if (direct) return direct;
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            (void)key;
            json_t *hit = find(child, name, depth + 1); if (hit) return hit;
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) { json_t *hit = find(child, name, depth + 1); if (hit) return hit; }
    }
    return NULL;
}
static int token_from(json_t *v, char *out, unsigned depth, int pagination) {
    if (!v || depth > 60) return 0;
    if (json_is_object(v)) {
        json_t *command = json_object_get(v, "continuationCommand");
        const char *s = str(json_object_get(command, "token"));
        if (!*s) s = str(json_object_get(json_object_get(v, "nextContinuationData"), "continuation"));
        if (!*s) s = str(json_object_get(json_object_get(v, "reloadContinuationData"), "continuation"));
        if (*s && strlen(s) < YT_COMMENT_TOKEN_MAX) { copy(out, YT_COMMENT_TOKEN_MAX, s); return 1; }
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (pagination && (!strcmp(key, "commentThreadRenderer") || !strcmp(key, "commentViewModel") ||
                !strcmp(key, "commentRenderer") || !strcmp(key, "replies") || !strcmp(key, "subMenuItems") ||
                !strcmp(key, "secondaryResults") || !strcmp(key, "frameworkUpdates"))) continue;
            if (token_from(child, out, depth + 1, pagination)) return 1;
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) if (token_from(child, out, depth + 1, pagination)) return 1;
    }
    return 0;
}
static int initial_token(json_t *v, char *out, unsigned depth) {
    if (!v || depth > 60) return 0;
    if (json_is_object(v)) {
        const char *markers[] = {"sectionIdentifier", "targetId", "panelIdentifier", "identifier"};
        for (unsigned i = 0; i < sizeof markers / sizeof *markers; ++i) {
            if (strstr(str(json_object_get(v, markers[i])), "comment") && token_from(v, out, 0, 1)) return 1;
        }
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "secondaryResults")) continue;
            if (initial_token(child, out, depth + 1)) return 1;
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) if (initial_token(child, out, depth + 1)) return 1;
    }
    return 0;
}
typedef struct {
    json_t *entities[128]; unsigned entities_count, visited;
    yt_comments_page_t *out;
} Parser;
static void entities(Parser *p, json_t *v, unsigned depth) {
    if (!v || depth > 60 || ++p->visited > 200000) return;
    if (json_is_object(v)) {
        json_t *entity = json_object_get(v, "commentEntityPayload");
        if (entity && p->entities_count < 128) p->entities[p->entities_count++] = entity;
        else {
            const char *key; json_t *child;
            json_object_foreach(v, key, child) { (void)key; entities(p, child, depth + 1); }
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) entities(p, child, depth + 1);
    }
}
static json_t *entity_for(Parser *p, json_t *view) {
    const char *key = str(json_object_get(view, "commentKey"));
    const char *toolbar = str(json_object_get(view, "toolbarStateKey"));
    for (unsigned i = 0; i < p->entities_count; ++i) {
        json_t *e = p->entities[i], *props = json_object_get(e, "properties");
        if ((*key && !strcmp(key, str(json_object_get(e, "key")))) ||
            (*toolbar && !strcmp(toolbar, str(json_object_get(props, "toolbarStateKey"))))) return e;
    }
    return NULL;
}
static void add(Parser *p, json_t *renderer, json_t *entity, json_t *replies) {
    if (p->out->count >= YT_COMMENT_PAGE_MAX || (!renderer && !entity)) return;
    yt_comment_t *c = &p->out->items[p->out->count];
    memset(c, 0, sizeof *c);
    if (entity) {
        json_t *props = json_object_get(entity, "properties"), *toolbar = json_object_get(entity, "toolbar");
        copy(c->id, sizeof c->id, str(json_object_get(props, "commentId")));
        if (!c->id[0]) copy(c->id, sizeof c->id, str(json_object_get(entity, "key")));
        copy(c->author, sizeof c->author, str(json_object_get(json_object_get(entity, "author"), "displayName")));
        yt_avatar_url(c->avatar_url, sizeof c->avatar_url,
            str(json_object_get(json_object_get(entity, "author"), "avatarThumbnailUrl")));
        if (!c->avatar_url[0]) yt_avatar_pick(c->avatar_url, sizeof c->avatar_url, json_object_get(entity, "avatar"));
        text(json_object_get(props, "content"), c->text, sizeof c->text);
        text(json_object_get(props, "publishedTime"), c->published, sizeof c->published);
        text(json_object_get(toolbar, "likeCountNotliked"), c->likes, sizeof c->likes);
        if (!c->likes[0]) text(json_object_get(toolbar, "likeCountNotLiked"), c->likes, sizeof c->likes);
        if (!c->likes[0]) text(json_object_get(toolbar, "likeCount"), c->likes, sizeof c->likes);
        text(json_object_get(toolbar, "replyCount"), c->replies, sizeof c->replies);
    } else {
        copy(c->id, sizeof c->id, str(json_object_get(renderer, "commentId")));
        text(json_object_get(renderer, "authorText"), c->author, sizeof c->author);
        yt_avatar_pick(c->avatar_url, sizeof c->avatar_url, json_object_get(renderer, "authorThumbnail"));
        text(json_object_get(renderer, "contentText"), c->text, sizeof c->text);
        text(json_object_get(renderer, "publishedTimeText"), c->published, sizeof c->published);
        text(json_object_get(renderer, "voteCount"), c->likes, sizeof c->likes);
        text(json_object_get(renderer, "replyCount"), c->replies, sizeof c->replies);
    }
    if (!c->text[0]) return;
    for (int i = 0; i < p->out->count; ++i)
        if (c->id[0] && !strcmp(c->id, p->out->items[i].id)) return;
    c->truncated = strlen(c->text) >= sizeof c->text - 4;
    if (!c->author[0]) copy(c->author, sizeof c->author, vt_str(S_YOUTUBE_USER));
    if (replies) token_from(replies, c->reply_token, 0, 0);
    ++p->out->count;
}
static void comments(Parser *p, json_t *v, unsigned depth) {
    if (!v || depth > 60 || p->out->count >= YT_COMMENT_PAGE_MAX || ++p->visited > 200000) return;
    if (json_is_object(v)) {
        json_t *thread = json_object_get(v, "commentThreadRenderer");
        json_t *content = thread ? json_object_get(thread, "comment") : NULL;
        if (thread && !content) content = thread;
        json_t *renderer = thread ? find(content, "commentRenderer", 0) : json_object_get(v, "commentRenderer");
        json_t *view = thread ? find(content, "commentViewModel", 0) : json_object_get(v, "commentViewModel");
        if (view && json_object_get(view, "commentViewModel")) view = json_object_get(view, "commentViewModel");
        if (thread || renderer || view) {
            add(p, renderer, entity_for(p, view), thread ? json_object_get(thread, "replies") : NULL);
            return;
        }
        const char *key; json_t *child;
        json_object_foreach(v, key, child) {
            if (!strcmp(key, "frameworkUpdates") || !strcmp(key, "secondaryResults")) continue;
            comments(p, child, depth + 1);
        }
    } else if (json_is_array(v)) {
        size_t i; json_t *child;
        json_array_foreach(v, i, child) comments(p, child, depth + 1);
    }
}
int yt_comments_parse(const char *data, size_t size, int initial, yt_comments_page_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    json_t *root = json_loadb(data, size, 0, NULL);
    if (!json_is_object(root) || json_object_get(root, "error")) { json_decref(root); return -1; }
    const char *vd = str(json_object_get(json_object_get(root, "responseContext"), "visitorData"));
    if (*vd && strlen(vd) < sizeof visitor) copy(visitor, sizeof visitor, vd);
    if (initial) initial_token(root, out->continuation, 0);
    else token_from(root, out->continuation, 0, 1);
    json_t *sort = find(root, "sortFilterSubMenuRenderer", 0);
    json_t *items = json_object_get(sort, "subMenuItems");
    for (int i = 0; i < 2; ++i) token_from(json_array_get(items, i), out->sort_tokens[i], 0, 0);
    Parser p = { .out = out }; entities(&p, root, 0); p.visited = 0;
    comments(&p, root, 0);
    if (!out->count) for (unsigned i = 0; i < p.entities_count; ++i) add(&p, NULL, p.entities[i], NULL);
    if (!out->count && !out->continuation[0]) {
        json_t *message = find(root, "messageRenderer", 0);
        text(json_object_get(message, "text"), out->message, sizeof out->message);
    }
    json_decref(root); return 0;
}
static int request(const char *id, const char *token, volatile int *cancel, yt_comments_page_t *out) {
    json_t *body = json_pack("{s:{s:{s:s,s:s,s:s,s:s}},s:s}", "context", "client",
        "clientName", "WEB", "clientVersion", WEB_VERSION, "hl", yt_region_hl(), "gl", yt_region_gl(),
        token && *token ? "continuation" : "videoId", token && *token ? token : id);
    if (!body) return -1;
    char *raw = json_dumps(body, JSON_COMPACT); json_decref(body);
    if (!raw) return -1;
    char visitor_header[1100]; snprintf(visitor_header, sizeof visitor_header, "X-Goog-Visitor-Id: %s", visitor);
    const char *headers[] = {"X-Youtube-Client-Name: 1", "X-Youtube-Client-Version: " WEB_VERSION,
        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64)",
        visitor[0] ? visitor_header : NULL, NULL};
    http_buf_t buf = {0}; long status = 0;
    int ret = http_post("https://www.youtube.com/youtubei/v1/next?prettyPrint=false", "application/json", raw,
        strlen(raw), headers, cancel, &buf, &status);
    free(raw);
    if (!ret && status == 200 && !(cancel && *cancel)) ret = yt_comments_parse(buf.data, buf.len, !token || !*token, out);
    else ret = -1;
    http_buf_free(&buf);
    if (ret < 0) snprintf(error, sizeof error, vt_str(S_ERR_COMMENTS_HTTP), status);
    return ret;
}
int yt_comments_get(const char *id, const char *token, int newest, volatile int *cancel, yt_comments_page_t *out) {
    error[0] = 0;
    if (!out || !yt_video_id_valid(id) || (token && strlen(token) >= YT_COMMENT_TOKEN_MAX)) return -1;
    memset(out, 0, sizeof *out);
    int initial = !token || !*token;
    int ret = request(id, token, cancel, out);
    if (ret < 0 || (cancel && *cancel) || !initial) return ret;
    if (out->continuation[0] && !out->count) {
        char next[YT_COMMENT_TOKEN_MAX]; copy(next, sizeof next, out->continuation);
        ret = request(id, next, cancel, out);
        if (ret < 0 || (cancel && *cancel)) return -1;
    }
    if (newest && out->sort_tokens[1][0]) {
        char next[YT_COMMENT_TOKEN_MAX]; copy(next, sizeof next, out->sort_tokens[1]);
        ret = request(id, next, cancel, out);
    } else if (newest) {
        snprintf(error, sizeof error, "%s", vt_str(S_ERR_NO_NEWEST));
        return -1;
    }
    return ret;
}
