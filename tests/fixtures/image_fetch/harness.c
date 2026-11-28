/* Host harness for src/paf_ui/image_fetch.c with a scripted vita-https. */
#define _DEFAULT_SOURCE
#include "paf_ui/image_fetch.h"
#include <vita_https.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static pthread_mutex_t gate_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate_cond = PTHREAD_COND_INITIALIZER;
static int gate_open = 1, in_flight, performs, clients, persistent;

void vt_log(const char *fmt, ...) { (void)fmt; }

VitaHttpsClient *vita_https_client_create(const VitaHttpsClientConfig *config) {
    persistent = config->persistent_connection;
    ++clients;
    return (VitaHttpsClient *)malloc(1);
}
void vita_https_client_destroy(VitaHttpsClient *client) { free(client); --clients; }

static void set_gate(int open) {
    pthread_mutex_lock(&gate_lock);
    gate_open = open;
    pthread_cond_broadcast(&gate_cond);
    pthread_mutex_unlock(&gate_lock);
}

static int flight(void) {
    pthread_mutex_lock(&gate_lock);
    int value = in_flight;
    pthread_mutex_unlock(&gate_lock);
    return value;
}

/* URLs script the response: /hold waits for the gate (or cancel), /missing
 * answers 404, /huge streams past the size cap, anything else returns its
 * own path as the body. */
int vita_https_perform(VitaHttpsClient *client, const VitaHttpsRequest *request, VitaHttpsResponse *response) {
    assert(client && request->write && request->cancel_flag);
    memset(response, 0, sizeof *response);
    pthread_mutex_lock(&gate_lock);
    ++performs;
    ++in_flight;
    if (strstr(request->url, "/hold")) {
        while (!gate_open && !*request->cancel_flag) {
            struct timespec wait = {0, 2000000};
            pthread_mutex_unlock(&gate_lock);
            nanosleep(&wait, NULL);
            pthread_mutex_lock(&gate_lock);
        }
    }
    --in_flight;
    pthread_mutex_unlock(&gate_lock);
    if (*request->cancel_flag) return -7;
    if (strstr(request->url, "/missing")) { response->status_code = 404; return -3; }
    if (strstr(request->url, "/huge")) {
        static char chunk[65536];
        for (int i = 0; i < 17; ++i)
            if (request->write(chunk, sizeof chunk, request->write_opaque) != sizeof chunk) return -5;
        response->status_code = 200;
        return 0;
    }
    const char *path = strstr(request->url, ".com/");
    path = path ? path + 4 : request->url;
    if (request->write(path, strlen(path), request->write_opaque) != strlen(path)) return -5;
    response->status_code = 200;
    return 0;
}

static VtImageResult wait_result(void) {
    VtImageResult result;
    for (int i = 0; i < 2000; ++i) {
        if (vt_image_poll(&result)) return result;
        usleep(1000);
    }
    assert(!"timed out waiting for an image");
    return result;
}

static void wait_in_flight(void) {
    for (int i = 0; i < 2000 && !flight(); ++i) usleep(1000);
    assert(flight() == 1);
}

static char url[128];
static const char *image_url(const char *path) {
    snprintf(url, sizeof url, "https://i.ytimg.com/%s", path);
    return url;
}

static void check_body(const VtImageResult *result, const char *path) {
    char expected[64];
    snprintf(expected, sizeof expected, "/%s", path);
    assert(result->result == 0 && result->image_size == strlen(expected));
    assert(!memcmp(result->image, expected, result->image_size));
}

int main(void) {
    VtImageResult result;
    /* Nothing runs before start; malformed URLs are refused. */
    assert(vt_image_submit(1, 0, 0, "v", image_url("a"), NULL) == -1);
    assert(!vt_image_poll(&result));
    assert(vt_image_start() == 0 && vt_image_start() == 0);
    assert(clients == 1 && persistent == 1);
    assert(vt_image_submit(1, 0, 0, "v", "http://i.ytimg.com/a", NULL) == -1);
    assert(vt_image_submit(1, 0, 0, "v", NULL, NULL) == -1);

    /* Results come back in submission order with their own bytes and keys. */
    assert(vt_image_submit(7, 1, 42, "aaaaaaaaaaa", image_url("one"), NULL) == 1);
    assert(vt_image_submit(7, 2, 42, "bbbbbbbbbbb", image_url("two"), NULL) == 1);
    result = wait_result();
    assert(result.kind == 7 && result.option == 1 && result.generation == 42 && !strcmp(result.video_id, "aaaaaaaaaaa"));
    check_body(&result, "one");
    free(result.image);
    result = wait_result();
    assert(result.option == 2 && !strcmp(result.video_id, "bbbbbbbbbbb"));
    check_body(&result, "two");
    free(result.image);

    /* While one transfer is held: duplicates are reported, the pending cap
     * applies, clearing drops only queued work, the held one still lands. */
    set_gate(0);
    assert(vt_image_submit(1, 0, 0, "held", image_url("hold"), NULL) == 1);
    wait_in_flight();
    assert(vt_image_submit(1, 0, 0, "held", image_url("hold"), NULL) == 0);
    for (int i = 1; i < VT_IMAGE_PENDING_MAX; ++i)
        assert(vt_image_submit(1, i, 0, "q", image_url("queued"), NULL) == 1);
    assert(vt_image_submit(1, 99, 0, "q", image_url("queued"), NULL) == -1);
    assert(vt_image_submit(1, 1, 0, "q", image_url("queued"), NULL) == 0);
    /* A different generation or video for the same cell is not a duplicate. */
    vt_image_clear_pending(-1);
    assert(vt_image_submit(1, 1, 5, "q", image_url("queued"), NULL) == 1);
    vt_image_clear_pending(-1);
    const int before = performs;
    set_gate(1);
    result = wait_result();
    assert(result.option == 0 && !strcmp(result.video_id, "held"));
    check_body(&result, "hold");
    free(result.image);
    usleep(20000);
    assert(performs == before && !vt_image_poll(&result));

    /* A finished but unpolled download still counts as a duplicate. */
    assert(vt_image_submit(1, 3, 0, "done", image_url("done"), NULL) == 1);
    for (int i = 0; i < 2000 && performs == before; ++i) usleep(1000);
    usleep(20000);
    assert(vt_image_submit(1, 3, 0, "done", image_url("done"), NULL) == 0);
    result = wait_result();
    check_body(&result, "done");
    free(result.image);
    assert(vt_image_submit(1, 3, 0, "done", image_url("done"), NULL) == 1);
    result = wait_result();
    free(result.image);

    /* HTTP errors and oversized bodies fail without leaking a buffer. */
    assert(vt_image_submit(1, 4, 0, "x", image_url("missing"), NULL) == 1);
    result = wait_result();
    assert(result.result == -1 && !result.image && !result.image_size);
    assert(vt_image_submit(1, 5, 0, "x", image_url("huge"), NULL) == 1);
    result = wait_result();
    assert(result.result == -1 && !result.image);

    /* Tags and URLs come back as submitted; the URL is part of the key, so
     * two avatars with the same kind/option/generation are both fetched. */
    assert(vt_image_submit(2, 0, 0, NULL, image_url("avatar-a"), "key:a") == 1);
    assert(vt_image_submit(2, 0, 0, NULL, image_url("avatar-b"), "key:b") == 1);
    assert(vt_image_submit(2, 0, 0, NULL, image_url("avatar-a"), "key:a") == 0);
    result = wait_result();
    assert(!strcmp(result.tag, "key:a") && !strcmp(result.url, image_url("avatar-a")) && !result.video_id[0]);
    check_body(&result, "avatar-a");
    free(result.image);
    result = wait_result();
    assert(!strcmp(result.tag, "key:b"));
    free(result.image);
    char long_tag[VT_IMAGE_TAG_MAX + 1];
    memset(long_tag, 'x', sizeof long_tag - 1);
    long_tag[sizeof long_tag - 1] = '\0';
    assert(vt_image_submit(2, 1, 0, NULL, image_url("avatar-c"), long_tag) == -1);
    assert(vt_image_submit(2, 1, 0, "too-long-video-id", image_url("avatar-c"), NULL) == -1);

    /* Pending counts are per kind; clearing one kind leaves the others. */
    set_gate(0);
    assert(vt_image_submit(3, 0, 0, NULL, image_url("hold"), NULL) == 1);
    wait_in_flight();
    assert(vt_image_submit(3, 1, 0, NULL, image_url("thumb"), NULL) == 1);
    assert(vt_image_submit(4, 0, 0, NULL, image_url("banner"), NULL) == 1);
    assert(vt_image_pending(3) == 2 && vt_image_pending(4) == 1 && vt_image_pending(-1) == 3);
    vt_image_clear_pending(3);
    assert(vt_image_pending(3) == 1 && vt_image_pending(4) == 1);
    set_gate(1);
    result = wait_result();
    assert(result.kind == 3 && result.option == 0);
    free(result.image);
    result = wait_result();
    assert(result.kind == 4);
    check_body(&result, "banner");
    free(result.image);
    usleep(20000);
    assert(!vt_image_poll(&result) && vt_image_pending(-1) == 0);

    /* Shutdown cancels a held transfer, frees unpolled work and can restart. */
    set_gate(0);
    assert(vt_image_submit(1, 6, 0, "x", image_url("hold"), NULL) == 1);
    wait_in_flight();
    assert(vt_image_submit(1, 7, 0, "x", image_url("queued"), NULL) == 1);
    vt_image_shutdown();
    assert(clients == 0 && !vt_image_poll(&result));
    assert(vt_image_submit(1, 8, 0, "x", image_url("a"), NULL) == -1);
    set_gate(1);
    assert(vt_image_start() == 0);
    assert(vt_image_submit(1, 9, 0, "x", image_url("again"), NULL) == 1);
    result = wait_result();
    check_body(&result, "again");
    free(result.image);
    vt_image_shutdown();
    vt_image_shutdown();
    assert(clients == 0);
    puts("image fetch scenarios passed");
    return 0;
}
