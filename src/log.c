/* Tuvia — diagnostics logs: ux0:data/Tuvia/log.txt (backend, decoders)
 * and ux0:data/Tuvia/boot.log (native UI).
 *
 * Logging never touches storage on the caller's thread. Lines go into an
 * in-memory buffer and one writer thread appends them to the files. Before
 * this, every line was a synchronous SceIo write under the app-wide I/O lock,
 * and the UI thread's boot.log line also reopened the file each time; a
 * download writing chunks or syncing a saved video under that same lock made
 * the UI wait, which showed up as frames of several hundred milliseconds. */
#include "log.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

#include "app.h"

#define VT_LOG_PATH VITUBE_DATA_DIR "/log.txt"
#define VT_LOG_PREV_PATH VITUBE_DATA_DIR "/log.prev.txt"
#define VT_BOOT_DIR "ux0:data/Tuvia"
#define VT_BOOT_PATH VT_BOOT_DIR "/boot.log"
#define VT_BOOT_PREV_PATH VT_BOOT_DIR "/boot.prev.log"
/* 00.16's core reported ENODEV for ux0 in this process; boot.log then falls
 * back to internal storage so module errors stay readable. */
#define VT_BOOT_FALLBACK_DIR "ur0:data/Tuvia"
#define VT_BOOT_FALLBACK_PATH VT_BOOT_FALLBACK_DIR "/boot.log"
#define VT_LOG_BUFFER (32 * 1024)
#define VT_LOG_SINKS 2
#define VT_LOG_INTERVAL_US 200000

/* Serializes EVERY ux0: file access this app makes — not just the logs.
 * Concurrent SceIo traffic from many threads was pinned as a real-hardware
 * crash cause (2026-08-27, eight core dumps: PC inside sceIoWrite under the
 * logger, and inside other sceIo calls while threads were logging). Whether
 * the fragility is in SceIo or in a community storage stack under ux0:,
 * fully serializing our own I/O removes the collisions. Other ux0: users
 * must hold this same lock via vt_io_lock()/vt_io_unlock(). Only the log
 * writer thread takes it for logging, so loggers never wait on storage. */
static pthread_mutex_t g_io_lock = PTHREAD_MUTEX_INITIALIZER;

void vt_io_lock(void)   { pthread_mutex_lock(&g_io_lock); }
void vt_io_unlock(void) { pthread_mutex_unlock(&g_io_lock); }

typedef struct {
    char data[VT_LOG_BUFFER];
    size_t used;
    unsigned dropped;
} LogBuffer;

/* Producers append to g_pending under g_buffer_lock; a drain swaps it with
 * g_spare (pointer swap only) and writes the spare outside that lock. */
static LogBuffer g_storage[2][VT_LOG_SINKS];
static LogBuffer *g_pending[VT_LOG_SINKS] = {&g_storage[0][0], &g_storage[0][1]};
static LogBuffer *g_spare[VT_LOG_SINKS] = {&g_storage[1][0], &g_storage[1][1]};
static pthread_mutex_t g_buffer_lock = PTHREAD_MUTEX_INITIALIZER;
/* One drain at a time (writer thread or an explicit flush), in order. */
static pthread_mutex_t g_drain_lock = PTHREAD_MUTEX_INITIALIZER;
static SceUID g_fd[VT_LOG_SINKS] = {-1, -1};
static int g_opened[VT_LOG_SINKS];
static int g_writer_started;
static pthread_once_t g_writer_once = PTHREAD_ONCE_INIT;

/* A crash followed by a relaunch is the usual case, so each run first moves
 * the previous run's file aside instead of truncating the evidence. */
static SceUID open_sink(int sink) {
    if (sink == 0) {
        sceIoMkdir(VITUBE_DATA_DIR, 0777);
        sceIoRemove(VT_LOG_PREV_PATH);
        sceIoRename(VT_LOG_PATH, VT_LOG_PREV_PATH);
        return sceIoOpen(VT_LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    }
    sceIoMkdir(VT_BOOT_DIR, 0777);
    sceIoRemove(VT_BOOT_PREV_PATH);
    sceIoRename(VT_BOOT_PATH, VT_BOOT_PREV_PATH);
    SceUID fd = sceIoOpen(VT_BOOT_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) {
        sceIoMkdir(VT_BOOT_FALLBACK_DIR, 0777);
        fd = sceIoOpen(VT_BOOT_FALLBACK_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    }
    return fd;
}

static void write_all(SceUID fd, const char *data, size_t size) {
    while (size) {
        int n = sceIoWrite(fd, data, size);
        if (n <= 0) return;
        data += n;
        size -= (size_t)n;
    }
}

static void drain(void) {
    pthread_mutex_lock(&g_drain_lock);
    pthread_mutex_lock(&g_buffer_lock);
    int any = 0;
    for (int sink = 0; sink < VT_LOG_SINKS; ++sink) {
        LogBuffer *full = g_pending[sink];
        g_pending[sink] = g_spare[sink];
        g_spare[sink] = full;
        any |= full->used || full->dropped;
    }
    pthread_mutex_unlock(&g_buffer_lock);
    if (any) {
        vt_io_lock();
        for (int sink = 0; sink < VT_LOG_SINKS; ++sink) {
            LogBuffer *buffer = g_spare[sink];
            if (!buffer->used && !buffer->dropped) continue;
            if (!g_opened[sink]) { g_opened[sink] = 1; g_fd[sink] = open_sink(sink); }
            if (g_fd[sink] >= 0) {
                write_all(g_fd[sink], buffer->data, buffer->used);
                if (buffer->dropped) {
                    char note[64];
                    int n = snprintf(note, sizeof note, "[log] %u lines dropped (buffer full)\n",
                                     buffer->dropped);
                    write_all(g_fd[sink], note, (size_t)n);
                }
            }
            buffer->used = 0;
            buffer->dropped = 0;
        }
        vt_io_unlock();
    }
    pthread_mutex_unlock(&g_drain_lock);
}

static void *writer(void *unused) {
    (void)unused;
    for (;;) {
        sceKernelDelayThread(VT_LOG_INTERVAL_US);
        drain();
    }
    return NULL;
}

static void start_writer(void) {
    pthread_t thread;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 16 * 1024);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    g_writer_started = pthread_create(&thread, &attributes, writer, NULL) == 0;
    pthread_attr_destroy(&attributes);
}

static void enqueue(int sink, const char *text, size_t size, int newline) {
    pthread_once(&g_writer_once, start_writer);
    const size_t needed = size + (newline ? 1 : 0);
    pthread_mutex_lock(&g_buffer_lock);
    LogBuffer *buffer = g_pending[sink];
    if (buffer->used + needed <= sizeof buffer->data) {
        memcpy(buffer->data + buffer->used, text, size);
        buffer->used += size;
        if (newline) buffer->data[buffer->used++] = '\n';
    } else ++buffer->dropped;
    const int unattended = !g_writer_started;
    pthread_mutex_unlock(&g_buffer_lock);
    /* No writer thread (creation failed): fall back to writing in place. */
    if (unattended) drain();
}

void vt_log_init(void) {
    pthread_once(&g_writer_once, start_writer);
}

void vt_log_flush(void) {
    drain();
}

void vt_log(const char *fmt, ...) {
    char line[384];
    SceDateTime now;
    sceRtcGetCurrentClockLocalTime(&now);
    int n = snprintf(line, sizeof line, "%02d:%02d:%02d ", now.hour, now.minute, now.second);
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
    va_end(ap);
    if (m <= 0) return;
    n += m;
    if ((size_t)n >= sizeof line - 1) n = (int)sizeof line - 2;
    line[n++] = '\n';
    enqueue(0, line, (size_t)n, 0);
}

/* boot.log lines start with the seconds since the process started, so a
 * stall can be lined up with what happened around it. */
void vt_log_boot(const char *message) {
    if (!message) return;
    char line[512];
    const unsigned long long ms = sceKernelGetProcessTimeWide() / 1000;
    int n = snprintf(line, sizeof line, "%4llu.%03llu %s", ms / 1000, ms % 1000, message);
    if (n < 0) return;
    if ((size_t)n >= sizeof line) n = (int)sizeof line - 1;
    enqueue(1, line, (size_t)n, 1);
}

/* Strong definition of the diagnostics sink that the decoder package
 * declares weak and empty (external/vita-hw-decoder/src/module_log.c), so
 * its internal error codes land in log.txt instead of being dropped. Its
 * call sites are one-shot, error-path, or throttled. */
void log_printf(const char *fmt, ...) {
    char line[352];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    vt_log("%s", line);
}
