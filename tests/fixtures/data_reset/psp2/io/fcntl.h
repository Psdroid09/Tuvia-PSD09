#include <fcntl.h>
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
int sceIoOpen(const char *, int, int);
int sceIoClose(int);
int sceIoRemove(const char *);
