/* GPL-3.0-only. Stream to .part, publish only a complete MP4. */
#include "net/download.h"
#include "ui/strings.h"
#include "yt/video_actions.h"
#include "app.h"
#include "log.h"
#include <vita_https.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static int joinable;
static volatile int cancelled;
static VtDownloadStatus status;
static uint64_t generation;
static char source[YT_URL_MAX], partial[208];
static yt_video_t saved_video;
static yt_watch_details_t saved_details;
static yt_comments_page_t saved_comments;
static void *saved_cover;
static size_t saved_cover_size;
typedef struct { int fd, io_failed; uint64_t bytes; } Writer;
void vt_download_status(VtDownloadStatus *out) {
    pthread_mutex_lock(&lock); *out = status; pthread_mutex_unlock(&lock);
}
void vt_download_snapshot(VtDownloadStatus *out, yt_video_t *video) {
    pthread_mutex_lock(&lock);
    *out = status;
    if (video) *video = saved_video;
    pthread_mutex_unlock(&lock);
}

int vt_download_copy_cover(uint64_t expected, void **cover, size_t *size) {
    *cover = NULL;
    *size = 0;
    pthread_mutex_lock(&lock);
    if (status.state == VT_DOWNLOAD_RUNNING && status.generation == expected && saved_cover) {
        *cover = malloc(saved_cover_size);
        if (*cover) {
            memcpy(*cover, saved_cover, saved_cover_size);
            *size = saved_cover_size;
        }
    }
    pthread_mutex_unlock(&lock);
    return *cover ? 0 : -1;
}

void vt_download_cancel_generation(uint64_t expected) {
    pthread_mutex_lock(&lock);
    if (status.state == VT_DOWNLOAD_RUNNING && status.generation == expected) cancelled = 1;
    pthread_mutex_unlock(&lock);
}

void vt_download_cancel(void) {
    VtDownloadStatus current;
    vt_download_status(&current);
    vt_download_cancel_generation(current.generation);
}

static uint64_t probe_size(void) {
    VitaHttpsClientConfig config = {0};
    config.connect_timeout_ms = 4000;
    config.request_timeout_ms = 5000;
    VitaHttpsClient *client = vita_https_client_create(&config);
    if (!client) return 0;
    VitaHttpsRequest request = {0};
    request.method = "HEAD";
    request.url = source;
    request.cancel_flag = &cancelled;
    VitaHttpsResponse response = {0};
    int result = vita_https_perform(client, &request, &response);
    vita_https_client_destroy(client);
    return result == 0 && response.status_code == 200 && response.content_length > 0 ?
        (uint64_t)response.content_length : 0;
}
static size_t write_chunk(const void *data, size_t size, void *opaque) {
    Writer *writer = opaque; size_t done = 0;
    if (cancelled || writer->io_failed) return 0;
    vt_io_lock();
    while (done < size && !cancelled) {
        int n = sceIoWrite(writer->fd, (const char *)data + done, size - done);
        if (n <= 0) { writer->io_failed = 1; break; }
        done += n;
    }
    vt_io_unlock();
    writer->bytes += done;
    pthread_mutex_lock(&lock); status.received = writer->bytes; pthread_mutex_unlock(&lock);
    return done;
}
static void *run(void *unused) {
    (void)unused;
    Writer writer = {-1, 0, 0}; char error[192] = ""; int ret = -1;
    VitaHttpsClient *client = NULL;
    VitaHttpsResponse response = {0};
    VtDownloadStatus initial; vt_download_status(&initial);
    vt_io_lock();
    sceIoMkdir(VITUBE_DATA_DIR, 0777);
    sceIoMkdir(VITUBE_DATA_DIR "/downloads", 0777);
    /* A completed file is never truncated by a second press. */
    SceIoStat st;
    int exists = sceIoGetstat(initial.path, &st) >= 0;
    if (!exists) writer.fd = sceIoOpen(partial, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    vt_io_unlock();
    if (exists) snprintf(error, sizeof error, "%s", vt_str(S_ERR_ALREADY_SAVED));
    else if (writer.fd < 0) snprintf(error, sizeof error, "%s", vt_str(S_ERR_CREATE_DOWNLOAD));
    else {
        if (!initial.total) {
            initial.total = probe_size();
            pthread_mutex_lock(&lock);
            status.total = initial.total;
            pthread_mutex_unlock(&lock);
        }
        VitaHttpsClientConfig config = {0};
        config.user_agent = "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip";
        config.connect_timeout_ms = 12000;
        config.request_timeout_ms = 6 * 60 * 60 * 1000;
        config.low_speed_bytes_per_second = 1024;
        config.low_speed_seconds = 30;
        client = vita_https_client_create(&config);
        VitaHttpsRequest request = {0};
        request.method = "GET"; request.url = source;
        request.write = write_chunk; request.write_opaque = &writer;
        request.cancel_flag = &cancelled;
        if (client) ret = vita_https_perform(client, &request, &response);
        if (writer.io_failed) snprintf(error, sizeof error, "%s", vt_str(S_ERR_WRITE));
        else if (ret < 0 || response.status_code != 200)
            snprintf(error, sizeof error, vt_str(S_ERR_DOWNLOAD_HTTP), response.status_code);
        else if (!writer.bytes || (initial.total && writer.bytes != initial.total) ||
                 (response.content_length > 0 && writer.bytes != (uint64_t)response.content_length))
            snprintf(error, sizeof error, "%s", vt_str(S_ERR_INCOMPLETE));
    }
    if (client) vita_https_client_destroy(client);
    int success = writer.fd >= 0 && !cancelled && !error[0];
    int cover_failed = 0;
    vt_io_lock();
    if (writer.fd >= 0) {
        if (success && sceIoSyncByFd(writer.fd, 0) < 0) success = 0;
        if (sceIoClose(writer.fd) < 0) success = 0;
        if (success && sceIoGetstat(initial.path, &st) >= 0) success = 0;
        if (success) {
            success = vt_saved_video_write(initial.path, &saved_video, &saved_details, &saved_comments) == 0;
            if (success && saved_cover)
                cover_failed = vt_saved_video_write_cover(initial.path, saved_cover, saved_cover_size) < 0;
            if (success && (cancelled || sceIoRename(partial, initial.path) < 0)) {
                vt_saved_video_remove(initial.path);
                success = 0;
            }
        }
        if (!success) sceIoRemove(partial);
    }
    vt_io_unlock();
    if (cover_failed) vt_log("Download cover could not be saved: %s", initial.video_id);
    if (!success && !cancelled && !error[0]) snprintf(error, sizeof error, "%s", vt_str(S_ERR_FINISH_SAVE));
    pthread_mutex_lock(&lock);
    free(saved_cover);
    saved_cover = NULL;
    status.state = success ? VT_DOWNLOAD_DONE : cancelled ? VT_DOWNLOAD_CANCELLED : VT_DOWNLOAD_FAILED;
    if (response.content_length > 0) status.total = response.content_length;
    snprintf(status.error, sizeof status.error, "%s", error);
    pthread_mutex_unlock(&lock);
    vt_log("Download %s: %s (%llu bytes)", initial.video_id,
        success ? "saved" : cancelled ? "cancelled" : "failed", (unsigned long long)writer.bytes);
    return NULL;
}
int vt_download_start(const yt_video_t *video, const yt_format_t *format,
                      const yt_watch_details_t *details, const yt_comments_page_t *comments,
                      const void *cover, size_t cover_size) {
    VtDownloadStatus current; vt_download_status(&current);
    if (current.state == VT_DOWNLOAD_RUNNING) return -1;
    if (!video || !format || !yt_video_id_valid(video->video_id) ||
        strncmp(format->url, "https://", 8) || format->itag <= 0) return -1;
    if (joinable) { pthread_join(thread, NULL); joinable = 0; }
    cancelled = 0;
    saved_details = *details;
    saved_comments = *comments;
    pthread_mutex_lock(&lock);
    saved_video = *video;
    saved_cover_size = cover && cover_size <= VT_SAVED_COVER_MAX ? cover_size : 0;
    if (saved_cover_size) {
        saved_cover = malloc(saved_cover_size);
        if (saved_cover) memcpy(saved_cover, cover, saved_cover_size);
    }
    snprintf(source, sizeof source, "%s", format->url);
    memset(&status, 0, sizeof status);
    status.state = VT_DOWNLOAD_RUNNING; status.itag = format->itag;
    status.generation = ++generation;
    status.total = format->content_length > 0 ? (uint64_t)format->content_length : 0;
    snprintf(status.video_id, sizeof status.video_id, "%s", video->video_id);
    snprintf(status.title, sizeof status.title, "%s", video->title);
    vt_saved_video_path(status.path, video->video_id, format->itag);
    snprintf(partial, sizeof partial, "%s.part", status.path);
    pthread_mutex_unlock(&lock);
    pthread_attr_t attr; pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    int result = pthread_create(&thread, &attr, run, NULL);
    pthread_attr_destroy(&attr);
    if (result) {
        pthread_mutex_lock(&lock);
        free(saved_cover);
        saved_cover = NULL;
        status.state = VT_DOWNLOAD_FAILED;
        snprintf(status.error, sizeof status.error, "%s", vt_str(S_ERR_DOWNLOAD_WORKER));
        pthread_mutex_unlock(&lock); return -1;
    }
    joinable = 1; return 0;
}
void vt_download_shutdown(void) {
    cancelled = 1;
    if (joinable) { pthread_join(thread, NULL); joinable = 0; }
}
