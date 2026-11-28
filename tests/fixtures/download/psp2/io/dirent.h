#include <sys/stat.h>

typedef struct {
    struct stat d_stat;
    char d_name[256];
} SceIoDirent;
int sceIoDopen(const char *path);
int sceIoDread(int handle, SceIoDirent *entry);
int sceIoDclose(int handle);
