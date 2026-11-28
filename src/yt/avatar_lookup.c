/* GPL-3.0-only. Public channel avatar fallback; never uses account credentials. */
#include "yt/avatar.h"
#include "yt/video_actions.h"
#include "yt/region.h"
#include "net/http.h"
#include <jansson.h>
#include <stdlib.h>
#include <string.h>
int yt_avatar_lookup(const char *id, volatile int *cancel, char *url, size_t cap) {
    if (!url || !cap || !yt_video_id_valid(id)) return -1;
    url[0] = 0;
    json_t *body = json_pack("{s:{s:{s:s,s:s,s:s,s:s}},s:s}", "context", "client",
        "clientName", "WEB", "clientVersion", "2.20250101", "hl", yt_region_hl(), "gl", yt_region_gl(), "videoId", id);
    char *raw = body ? json_dumps(body, JSON_COMPACT) : NULL; json_decref(body);
    if (!raw) return -1;
    const char *headers[] = {"X-Youtube-Client-Name: 1", "X-Youtube-Client-Version: 2.20250101",
        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64)", NULL};
    http_buf_t buf = {0}; long status = 0;
    int ret = http_post("https://www.youtube.com/youtubei/v1/next?prettyPrint=false", "application/json", raw, strlen(raw), headers, cancel, &buf, &status);
    free(raw);
    if (!ret && status == 200 && !(cancel && *cancel)) {
        json_t *root = json_loadb(buf.data, buf.len, 0, NULL);
        yt_avatar_owner(url, cap, root); json_decref(root);
    }
    http_buf_free(&buf);
    return url[0] ? 0 : -1;
}
