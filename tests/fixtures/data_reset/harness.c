/* Host harness for src/data_reset.c. Device paths such as "ux0:data/Tuvia"
 * map to "<root>/ux0/data/Tuvia". */
#include "data_reset.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static const char *root;
static void host(const char *device, char *out, size_t size) {
    const char *colon = strchr(device, ':');
    snprintf(out, size, "%s/%.*s%s", root, (int)(colon - device), device, colon + 1);
}
void vt_io_lock(void) {}
void vt_io_unlock(void) {}
int sceIoOpen(const char *p, int flags, int mode) { char h[512]; host(p, h, sizeof h); return open(h, flags, mode); }
int sceIoClose(int fd) { return close(fd); }
int sceIoRemove(const char *p) { char h[512]; host(p, h, sizeof h); return unlink(h); }
int sceIoRmdir(const char *p) { char h[512]; host(p, h, sizeof h); return rmdir(h); }
int sceIoGetstat(const char *p, SceIoStat *st) { char h[512]; host(p, h, sizeof h); return stat(h, st); }

static DIR *dirs[16];
static char dir_paths[16][512];
int sceIoDopen(const char *p) {
    for (int i = 1; i < 16; ++i) if (!dirs[i]) {
        host(p, dir_paths[i], sizeof dir_paths[i]);
        dirs[i] = opendir(dir_paths[i]);
        return dirs[i] ? i : -1;
    }
    return -1;
}
int sceIoDread(int fd, SceIoDirent *entry) {
    struct dirent *row = readdir(dirs[fd]);
    if (!row) return 0;
    snprintf(entry->d_name, sizeof entry->d_name, "%s", row->d_name);
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir_paths[fd], row->d_name);
    lstat(path, &entry->d_stat);
    return 1;
}
int sceIoDclose(int fd) { int r = closedir(dirs[fd]); dirs[fd] = NULL; return r; }

static void touch(const char *device) {
    char h[512]; host(device, h, sizeof h);
    FILE *f = fopen(h, "w"); CHECK(f); fputs("x", f); fclose(f);
}
static int exists(const char *device) { char h[512]; struct stat st; host(device, h, sizeof h); return !stat(h, &st); }

int main(int argc, char **argv) {
    CHECK(argc == 2);
    root = argv[1];
    char h[512];
    host("ux0:data", h, sizeof h); mkdir(h, 0777);
    host(VITUBE_DATA_DIR, h, sizeof h); CHECK(!mkdir(h, 0777));
    host(VITUBE_DATA_DIR "/downloads", h, sizeof h); CHECK(!mkdir(h, 0777));
    host(VITUBE_DATA_DIR "/downloads/nested", h, sizeof h); CHECK(!mkdir(h, 0777));
    touch(VITUBE_OAUTH_PATH);
    touch(VITUBE_STATE_PATH);
    touch(VITUBE_DATA_DIR "/downloads/abcdefghijk-18.mp4");
    touch(VITUBE_DATA_DIR "/downloads/nested/x.json");
    touch("ux0:data/other-app.txt");

    /* Without the marker a launch changes nothing. */
    CHECK(vt_data_reset_apply() == 0);
    CHECK(exists(VITUBE_OAUTH_PATH) && exists(VITUBE_DATA_DIR "/downloads/nested/x.json"));

    /* Confirming writes the marker; the next launch wipes the whole folder. */
    CHECK(vt_data_reset_request() == 0);
    CHECK(exists(VITUBE_RESET_FLAG_PATH));
    CHECK(vt_data_reset_apply() == 1);
    CHECK(!exists(VITUBE_DATA_DIR));
    /* Only Tuvia's folder: other apps' data stays. */
    CHECK(exists("ux0:data/other-app.txt"));

    /* A later launch has nothing to do. */
    CHECK(vt_data_reset_apply() == 0);
    puts("data reset ok");
    return 0;
}
