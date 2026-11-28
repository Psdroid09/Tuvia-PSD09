/* GPL-3.0-only. Only published MP4s appear in the download library. */
#include "net/saved_video.h"
#include "app.h"
#include "log.h"
#include "yt/video_actions.h"
#include <jansson.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOWNLOAD_DIR VITUBE_DATA_DIR "/downloads"
#define SIDECAR_SUFFIX ".json"
#define COVER_SUFFIX ".cover"
#define SIDECAR_PATH_CAPACITY (VT_SAVED_PATH_CAPACITY + sizeof SIDECAR_SUFFIX)

int vt_saved_video_path(char path[VT_SAVED_PATH_CAPACITY], const char *id, int itag) {
    if (!yt_video_id_valid(id) || itag <= 0) return -1;
    snprintf(path, VT_SAVED_PATH_CAPACITY, DOWNLOAD_DIR "/%s-%d.mp4", id, itag);
    return 0;
}

static int write_bytes(int fd, const char *data, size_t size) {
    while (size) {
        int n = sceIoWrite(fd, data, size);
        if (n <= 0) return -1;
        data += n;
        size -= n;
    }
    return 0;
}

static int write_json(const char *data, size_t size, void *opaque) {
    return write_bytes(*(int *)opaque, data, size);
}

int vt_saved_video_write(const char *path, const yt_video_t *video,
                         const yt_watch_details_t *details, const yt_comments_page_t *comments) {
    json_t *rows = json_array();
    if (!rows) return -1;
    for (int i = 0; i < comments->count && i < YT_COMMENT_PAGE_MAX; ++i) {
        const yt_comment_t *row = &comments->items[i];
        json_t *entry = json_pack("{s:s,s:s,s:s,s:i}", "author", row->author,
            "text", row->text, "published", row->published, "truncated", row->truncated);
        if (!entry || json_array_append_new(rows, entry) < 0) { json_decref(rows); return -1; }
    }
    json_t *root = json_pack("{s:i,s:s,s:s,s:s,s:s,s:s,s:o}", "version", 1,
        "title", details->title[0] ? details->title : video->title,
        "author", details->channel[0] ? details->channel : video->channel,
        "description", details->description, "duration", video->duration,
        "commentMessage", comments->message, "comments", rows);
    if (!root) return -1;
    char target[SIDECAR_PATH_CAPACITY], partial[SIDECAR_PATH_CAPACITY + 5];
    snprintf(target, sizeof target, "%s" SIDECAR_SUFFIX, path);
    snprintf(partial, sizeof partial, "%s.part", target);
    int fd = sceIoOpen(partial, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    int ret = -1;
    if (fd >= 0) {
        ret = json_dump_callback(root, write_json, &fd, JSON_COMPACT | JSON_ENSURE_ASCII);
        if (!ret) ret = sceIoSyncByFd(fd, 0);
        if (sceIoClose(fd) < 0) ret = -1;
        if (!ret) {
            // Recover orphan metadata from an interrupted earlier download.
            sceIoRemove(target);
            ret = sceIoRename(partial, target);
        }
        if (ret < 0) sceIoRemove(partial);
    }
    json_decref(root);
    return ret;
}

void vt_saved_video_remove(const char *path) {
    char target[VT_SAVED_PATH_CAPACITY + sizeof COVER_SUFFIX];
    snprintf(target, sizeof target, "%s" SIDECAR_SUFFIX, path);
    sceIoRemove(target);
    snprintf(target, sizeof target, "%s" COVER_SUFFIX, path);
    sceIoRemove(target);
}

int vt_saved_video_write_cover(const char *path, const void *image, size_t size) {
    if (!image || !size || size > VT_SAVED_COVER_MAX) return -1;
    char target[VT_SAVED_PATH_CAPACITY + sizeof COVER_SUFFIX], partial[sizeof target + 5];
    snprintf(target, sizeof target, "%s" COVER_SUFFIX, path);
    snprintf(partial, sizeof partial, "%s.part", target);
    int fd = sceIoOpen(partial, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return -1;
    int ret = write_bytes(fd, image, size);
    if (!ret) ret = sceIoSyncByFd(fd, 0);
    if (sceIoClose(fd) < 0) ret = -1;
    if (!ret) {
        sceIoRemove(target);
        ret = sceIoRename(partial, target);
    }
    if (ret < 0) sceIoRemove(partial);
    return ret;
}

int vt_saved_video_read_cover(const char *path, void **image, size_t *size) {
    *image = NULL;
    *size = 0;
    char target[VT_SAVED_PATH_CAPACITY + sizeof COVER_SUFFIX];
    snprintf(target, sizeof target, "%s" COVER_SUFFIX, path);
    SceIoStat stat;
    if (sceIoGetstat(target, &stat) < 0 || stat.st_size <= 0 || stat.st_size > VT_SAVED_COVER_MAX) return -1;
    const size_t len = stat.st_size;
    char *data = malloc(len);
    if (!data) return -1;
    int fd = sceIoOpen(target, SCE_O_RDONLY, 0);
    size_t offset = 0;
    if (fd >= 0) {
        while (offset < len) {
            int n = sceIoRead(fd, data + offset, len - offset);
            if (n <= 0) break;
            offset += n;
        }
        sceIoClose(fd);
    }
    if (offset != len) { free(data); return -1; }
    *image = data;
    *size = len;
    return 0;
}

static size_t read_json(void *data, size_t size, void *opaque) {
    int n = sceIoRead(*(int *)opaque, data, size);
    return n < 0 ? 0 : n;
}

static void read_text(char *out, size_t capacity, json_t *object, const char *key) {
    const char *text = json_string_value(json_object_get(object, key));
    if (!text || !*text) return;
    size_t length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
        while (length && ((unsigned char)text[length] & 0xc0) == 0x80) --length;
    }
    snprintf(out, capacity, "%.*s", (int)length, text);
}

void vt_saved_video_read(const char *path, yt_video_t *video, yt_watch_details_t *details,
                         yt_comments_page_t *comments) {
    char target[SIDECAR_PATH_CAPACITY];
    snprintf(target, sizeof target, "%s" SIDECAR_SUFFIX, path);
    SceIoStat stat;
    int fd = sceIoGetstat(target, &stat) >= 0 && stat.st_size > 0 && stat.st_size <= 768 * 1024 ?
        sceIoOpen(target, SCE_O_RDONLY, 0) : -1;
    if (fd < 0) return;
    json_t *root = json_load_callback(read_json, &fd, 0, NULL);
    sceIoClose(fd);
    if (json_integer_value(json_object_get(root, "version")) == 1) {
        read_text(video->title, sizeof video->title, root, "title");
        read_text(video->channel, sizeof video->channel, root, "author");
        read_text(video->duration, sizeof video->duration, root, "duration");
        if (details) {
            read_text(details->title, sizeof details->title, root, "title");
            read_text(details->channel, sizeof details->channel, root, "author");
            read_text(details->description, sizeof details->description, root, "description");
        }
        if (comments) {
            read_text(comments->message, sizeof comments->message, root, "commentMessage");
            json_t *entry;
            size_t i;
            json_array_foreach(json_object_get(root, "comments"), i, entry) {
                if (comments->count == YT_COMMENT_PAGE_MAX) break;
                yt_comment_t *row = &comments->items[comments->count++];
                read_text(row->author, sizeof row->author, entry, "author");
                read_text(row->text, sizeof row->text, entry, "text");
                read_text(row->published, sizeof row->published, entry, "published");
                row->truncated = json_integer_value(json_object_get(entry, "truncated")) != 0;
            }
        }
    }
    json_decref(root);
}

int vt_saved_video_list(int offset, yt_video_list_t *out, int itags[YT_LIST_MAX]) {
    SceIoStat stat;
    if (sceIoGetstat(DOWNLOAD_DIR, &stat) < 0) return 0;
    int fd = sceIoDopen(DOWNLOAD_DIR);
    if (fd < 0) return -1;
    int seen = 0, read;
    SceIoDirent entry = {0};
    while ((read = sceIoDread(fd, &entry)) > 0) {
        const char *name = entry.d_name;
        if (!SCE_S_ISREG(entry.d_stat.st_mode) || entry.d_stat.st_size <= 0 ||
            strlen(name) < YT_VIDEO_ID_LEN + 5 || name[YT_VIDEO_ID_LEN - 1] != '-') continue;
        const char *tag = name + YT_VIDEO_ID_LEN;
        if (*tag < '1' || *tag > '9') continue;
        char *suffix;
        long itag = strtol(tag, &suffix, 10);
        if (strcmp(suffix, ".mp4") || itag <= 0 || itag > INT_MAX) continue;
        char id[YT_VIDEO_ID_LEN], path[VT_SAVED_PATH_CAPACITY];
        snprintf(id, sizeof id, "%.*s", YT_VIDEO_ID_LEN - 1, name);
        if (vt_saved_video_path(path, id, (int)itag) < 0 || strcmp(strrchr(path, '/') + 1, name)) continue;
        if (seen++ < offset) continue;
        if (out->count == YT_LIST_MAX) {
            snprintf(out->continuation, sizeof out->continuation, "%d", seen - 1);
            break;
        }
        yt_video_t *video = &out->items[out->count];
        memcpy(video->video_id, id, sizeof id);
        vt_saved_video_read(path, video, NULL, NULL);
        itags[out->count++] = (int)itag;
    }
    sceIoDclose(fd);
    return read < 0 ? -1 : 0;
}
