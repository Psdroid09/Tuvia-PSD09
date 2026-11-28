/* Host stub: the SceIo calls src/log.c makes, backed by real files. */
#ifndef VT_TEST_LOG_FCNTL_H
#define VT_TEST_LOG_FCNTL_H
#include <fcntl.h>
#include <stddef.h>
typedef int SceUID;
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
#define SCE_O_APPEND O_APPEND
SceUID sceIoOpen(const char *path, int flags, int mode);
int sceIoWrite(SceUID fd, const void *data, size_t size);
int sceIoClose(SceUID fd);
int sceIoRename(const char *from, const char *to);
int sceIoRemove(const char *path);
#endif
