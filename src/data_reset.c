/* Tuvia — "Clear data" from Settings. See data_reset.h. */
#include "data_reset.h"
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <string.h>
#include "log.h"

int vt_data_reset_request(void) {
    vt_io_lock();
    const int fd = sceIoOpen(VITUBE_RESET_FLAG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    const int ok = fd >= 0;
    if (ok) sceIoClose(fd);
    vt_io_unlock();
    return ok ? 0 : -1;
}

/* Deletes a directory and everything below it. Returns 0 when all of it is gone. */
static int remove_tree(const char *path, int depth) {
    if (depth > 8) return -1;
    const int dir = sceIoDopen(path);
    if (dir < 0) return -1;
    int failed = 0;
    SceIoDirent entry;
    for (;;) {
        memset(&entry, 0, sizeof entry);
        if (sceIoDread(dir, &entry) <= 0) break;
        if (!strcmp(entry.d_name, ".") || !strcmp(entry.d_name, "..")) continue;
        char child[512];
        if (snprintf(child, sizeof child, "%s/%s", path, entry.d_name) >= (int)sizeof child) { failed = 1; continue; }
        if (SCE_S_ISDIR(entry.d_stat.st_mode)) {
            if (remove_tree(child, depth + 1) < 0) failed = 1;
        } else if (sceIoRemove(child) < 0) failed = 1;
    }
    sceIoDclose(dir);
    if (sceIoRmdir(path) < 0) failed = 1;
    return failed ? -1 : 0;
}

int vt_data_reset_apply(void) {
    SceIoStat stat;
    memset(&stat, 0, sizeof stat);
    if (sceIoGetstat(VITUBE_RESET_FLAG_PATH, &stat) < 0) return 0;
    if (remove_tree(VITUBE_DATA_DIR, 0) == 0) return 1;
    /* Never leave the marker behind: a second launch would wipe again. */
    sceIoRemove(VITUBE_RESET_FLAG_PATH);
    return -1;
}
