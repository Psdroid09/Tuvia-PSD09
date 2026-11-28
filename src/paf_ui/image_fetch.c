/* GPL-3.0-only. See image_fetch.h. */
#include "paf_ui/image_fetch.h"
#include "log.h"
#include <vita_https.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum { SLOT_FREE, SLOT_QUEUED, SLOT_RUNNING, SLOT_DONE };
typedef struct {
    int state;
    uint64_t order;                /* submission order, FIFO for start and poll */
    VtImageResult result;          /* key fields, url and tag set at submit */
} Slot;
typedef struct {
    unsigned char *data;
    size_t len, cap;
} Buffer;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t worker;
static int running, exiting;
static volatile int cancel;
static uint64_t next_order;
static Slot slots[VT_IMAGE_SLOTS];
static VitaHttpsClient *client;

static size_t buffer_write(const void *data, size_t size, void *opaque) {
    Buffer *buffer = opaque;
    if (size > VT_IMAGE_BYTES_MAX - buffer->len) return 0; /* aborts the transfer */
    if (buffer->len + size > buffer->cap) {
        size_t cap = buffer->cap ? buffer->cap : 32768;
        while (cap < buffer->len + size) cap *= 2;
        if (cap > VT_IMAGE_BYTES_MAX) cap = VT_IMAGE_BYTES_MAX;
        unsigned char *grown = realloc(buffer->data, cap);
        if (!grown) return 0;
        buffer->data = grown;
        buffer->cap = cap;
    }
    memcpy(buffer->data + buffer->len, data, size);
    buffer->len += size;
    return size;
}

static int download(const char *url, Buffer *buffer) {
    VitaHttpsRequest request = {.url = url, .write = buffer_write, .write_opaque = buffer, .cancel_flag = &cancel};
    VitaHttpsResponse response = {0};
    const int ret = vita_https_perform(client, &request, &response);
    if (ret == 0 && response.status_code == 200 && buffer->len) return 0;
    vt_log("image: transport=%d status=%ld bytes=%u", ret, response.status_code, (unsigned)buffer->len);
    return -1;
}

static Slot *oldest(int state) {
    Slot *found = NULL;
    for (int i = 0; i < VT_IMAGE_SLOTS; ++i)
        if (slots[i].state == state && (!found || slots[i].order < found->order)) found = &slots[i];
    return found;
}

static void *run(void *unused) {
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        Slot *slot;
        while (!exiting && !(slot = oldest(SLOT_QUEUED))) pthread_cond_wait(&wake, &lock);
        if (exiting) break;
        slot->state = SLOT_RUNNING;
        char url[YT_AVATAR_URL_MAX];
        memcpy(url, slot->result.url, sizeof url);
        pthread_mutex_unlock(&lock);
        Buffer buffer = {0};
        const int ret = download(url, &buffer);
        if (ret < 0) { free(buffer.data); buffer = (Buffer){0}; }
        pthread_mutex_lock(&lock);
        slot->result.result = ret;
        slot->result.image = buffer.data;
        slot->result.image_size = buffer.len;
        slot->state = SLOT_DONE;
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

int vt_image_start(void) {
    pthread_mutex_lock(&lock);
    const int already = running;
    pthread_mutex_unlock(&lock);
    if (already) return 0;
    VitaHttpsClientConfig config = {
        .user_agent = "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip",
        .connect_timeout_ms = 12000,
        .request_timeout_ms = 20000,
        /* Only this thread performs with the client; i.ytimg.com is not one
         * of the googlevideo hosts that misbehave on reused handles. */
        .persistent_connection = 1,
    };
    client = vita_https_client_create(&config);
    if (!client) return -1;
    cancel = 0;
    exiting = 0;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    const int ret = pthread_create(&worker, &attr, run, NULL);
    pthread_attr_destroy(&attr);
    if (ret) {
        vita_https_client_destroy(client);
        client = NULL;
        return -1;
    }
    pthread_mutex_lock(&lock);
    running = 1;
    pthread_mutex_unlock(&lock);
    return 0;
}

void vt_image_shutdown(void) {
    pthread_mutex_lock(&lock);
    if (!running) { pthread_mutex_unlock(&lock); return; }
    exiting = 1;
    cancel = 1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(worker, NULL);
    pthread_mutex_lock(&lock);
    for (int i = 0; i < VT_IMAGE_SLOTS; ++i) {
        free(slots[i].result.image);
        memset(&slots[i], 0, sizeof slots[i]);
    }
    running = 0;
    pthread_mutex_unlock(&lock);
    vita_https_client_destroy(client);
    client = NULL;
}

int vt_image_submit(int kind, int option, uint64_t generation, const char *video_id, const char *url,
                    const char *tag) {
    if (!url || strncmp(url, "https://", 8) || strlen(url) >= YT_AVATAR_URL_MAX) return -1;
    if (!video_id) video_id = "";
    if (!tag) tag = "";
    if (strlen(video_id) >= YT_VIDEO_ID_LEN || strlen(tag) >= VT_IMAGE_TAG_MAX) return -1;
    pthread_mutex_lock(&lock);
    int pending = 0;
    Slot *free_slot = NULL;
    for (int i = 0; i < VT_IMAGE_SLOTS; ++i) {
        Slot *slot = &slots[i];
        if (slot->state == SLOT_FREE) { if (!free_slot) free_slot = slot; continue; }
        if (slot->result.kind == kind && slot->result.option == option &&
            slot->result.generation == generation && !strcmp(slot->result.video_id, video_id) &&
            !strcmp(slot->result.url, url)) {
            pthread_mutex_unlock(&lock);
            return 0;
        }
        if (slot->state != SLOT_DONE) ++pending;
    }
    if (!running || !free_slot || pending >= VT_IMAGE_PENDING_MAX) {
        pthread_mutex_unlock(&lock);
        return -1;
    }
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->state = SLOT_QUEUED;
    free_slot->order = ++next_order;
    strcpy(free_slot->result.url, url);
    strcpy(free_slot->result.tag, tag);
    strcpy(free_slot->result.video_id, video_id);
    free_slot->result.kind = kind;
    free_slot->result.option = option;
    free_slot->result.generation = generation;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return 1;
}

int vt_image_poll(VtImageResult *out) {
    pthread_mutex_lock(&lock);
    Slot *slot = oldest(SLOT_DONE);
    if (slot) {
        *out = slot->result;
        memset(slot, 0, sizeof *slot);
    }
    pthread_mutex_unlock(&lock);
    return slot != NULL;
}

int vt_image_pending(int kind) {
    int count = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < VT_IMAGE_SLOTS; ++i)
        if ((slots[i].state == SLOT_QUEUED || slots[i].state == SLOT_RUNNING) &&
            (kind < 0 || slots[i].result.kind == kind)) ++count;
    pthread_mutex_unlock(&lock);
    return count;
}

void vt_image_clear_pending(int kind) {
    pthread_mutex_lock(&lock);
    for (int i = 0; i < VT_IMAGE_SLOTS; ++i)
        if (slots[i].state == SLOT_QUEUED && (kind < 0 || slots[i].result.kind == kind))
            memset(&slots[i], 0, sizeof slots[i]);
    pthread_mutex_unlock(&lock);
}
