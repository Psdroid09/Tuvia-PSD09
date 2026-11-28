#include <fcntl.h>
#include <stddef.h>
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_RDONLY O_RDONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
int sceIoOpen(const char *, int, int);
int sceIoWrite(int, const void *, size_t);
int sceIoRead(int, void *, size_t);
int sceIoClose(int);
int sceIoSyncByFd(int, int);
int sceIoRename(const char *, const char *);
int sceIoRemove(const char *);
