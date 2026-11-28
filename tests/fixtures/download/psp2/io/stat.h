#include <sys/stat.h>
typedef struct stat SceIoStat;
#define SCE_S_ISREG S_ISREG
int sceIoMkdir(const char *, int);
int sceIoGetstat(const char *, SceIoStat *);
