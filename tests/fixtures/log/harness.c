/* Host harness for src/log.c: logging is buffered and written by a
 * background thread, never on the caller's thread. Device paths such as
 * "ux0:data/Tuvia/log.txt" map to "<root>/ux0/data/Tuvia/log.txt". */
#include "log.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static const char *root;
static void host_path(const char *device, char *out, size_t size) {
    const char *colon = strchr(device, ':');
    snprintf(out, size, "%s/%.*s%s", root, (int)(colon - device), device, colon + 1);
}
SceUID sceIoOpen(const char *path, int flags, int mode) {
    char p[512]; host_path(path, p, sizeof p);
    int fd = open(p, flags, mode);
    return fd < 0 ? -1 : fd;
}
int sceIoWrite(SceUID fd, const void *data, size_t size) { return (int)write(fd, data, size); }
int sceIoClose(SceUID fd) { return close(fd); }
int sceIoRename(const char *from, const char *to) {
    char a[512], b[512]; host_path(from, a, sizeof a); host_path(to, b, sizeof b);
    return rename(a, b);
}
int sceIoRemove(const char *path) { char p[512]; host_path(path, p, sizeof p); return unlink(p); }
int sceIoMkdir(const char *path, int mode) {
    char p[512]; host_path(path, p, sizeof p);
    for (char *s = p + strlen(root) + 1; *s; ++s)
        if (*s == '/') { *s = 0; mkdir(p, (mode_t)mode); *s = '/'; }
    return mkdir(p, (mode_t)mode);
}
int sceKernelDelayThread(unsigned usec) { usleep(usec); return 0; }
int sceRtcGetCurrentClockLocalTime(SceDateTime *t) { memset(t, 0, sizeof *t); t->hour = 12; return 0; }
uint64_t sceKernelGetProcessTimeWide(void) { return 1234567; }  /* boot lines start "   1.234 " */

static char *slurp(const char *device) {
    char p[512]; host_path(device, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    static char data[1 << 20];
    size_t n = fread(data, 1, sizeof data - 1, f);
    fclose(f);
    data[n] = 0;
    return data;
}
static int count(const char *haystack, const char *needle) {
    int n = 0;
    for (const char *s = haystack; (s = strstr(s, needle)); s += strlen(needle)) ++n;
    return n;
}
static void *producer(void *arg) {
    for (int i = 0; i < 200; ++i) vt_log("thread %ld line %d", (long)(size_t)arg, i);
    return NULL;
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    root = argv[1];
    /* Previous run's boot.log survives as boot.prev.log. */
    sceIoMkdir("ux0:data/Tuvia", 0777);
    char p[512]; host_path("ux0:data/Tuvia/boot.log", p, sizeof p);
    FILE *old = fopen(p, "w"); fputs("previous run\n", old); fclose(old);

    /* Callers never wait on storage: with the I/O lock held (a download
     * writing a chunk), logging still returns at once. A synchronous logger
     * would deadlock here on the non-recursive lock. */
    vt_io_lock();
    vt_log_boot("first boot line");
    vt_log("backend %d", 7);
    usleep(400000);
    char *boot = slurp("ux0:data/Tuvia/boot.log");
    CHECK(boot && !strcmp(boot, "previous run\n"));  /* nothing written while locked */
    vt_io_unlock();

    /* The writer thread drains on its own (polled: a busy host is slow). */
    /* slurp() reuses one buffer: test each file before reading the next. */
    for (int i = 0; i < 100; ++i) {
        char *l = slurp("ux0:data/Tuvia/log.txt");
        const int log_done = l && strstr(l, "backend 7") != NULL;
        boot = slurp("ux0:data/Tuvia/boot.log");
        if (log_done && boot && !strcmp(boot, "   1.234 first boot line\n")) break;
        usleep(50000);
    }
    boot = slurp("ux0:data/Tuvia/boot.log");
    CHECK(boot && !strcmp(boot, "   1.234 first boot line\n"));
    CHECK(!strcmp(slurp("ux0:data/Tuvia/boot.prev.log"), "previous run\n"));
    CHECK(!strcmp(slurp("ux0:data/Tuvia/log.txt"), "12:00:00 backend 7\n"));

    /* Many threads, no lost or torn lines, order kept per thread. */
    pthread_t threads[4];
    for (long t = 0; t < 4; ++t) pthread_create(&threads[t], NULL, producer, (void *)(size_t)t);
    for (int t = 0; t < 4; ++t) pthread_join(threads[t], NULL);
    vt_log_flush();
    char *log = slurp("ux0:data/Tuvia/log.txt");
    CHECK(count(log, "\n") == 801);
    CHECK(count(log, "thread 3 line 199\n") == 1);
    CHECK(strstr(log, "thread 2 line 10\n") < strstr(log, "thread 2 line 11\n"));

    /* A burst larger than the buffer drops lines and says so. */
    vt_io_lock();
    char line[200]; memset(line, 'x', sizeof line - 1); line[sizeof line - 1] = 0;
    for (int i = 0; i < 400; ++i) vt_log_boot(line);
    vt_io_unlock();
    vt_log_flush();
    boot = slurp("ux0:data/Tuvia/boot.log");
    CHECK(strstr(boot, "lines dropped (buffer full)\n"));
    CHECK(count(boot, "\n") < 401);

    /* Flush writes everything immediately. */
    vt_log_boot("last line");
    vt_log_flush();
    boot = slurp("ux0:data/Tuvia/boot.log");
    CHECK(strlen(boot) >= 10 && !strcmp(boot + strlen(boot) - 10, "last line\n"));
    puts("log ok");
    return 0;
}
