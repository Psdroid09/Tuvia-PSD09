#include <sys/stat.h>
typedef struct stat SceIoStat;
#define SCE_S_ISDIR S_ISDIR
int sceIoGetstat(const char *, SceIoStat *);
int sceIoRmdir(const char *);
