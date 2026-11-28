#pragma once
#include <cstdint>
using SceUID=int;
using SceSize=unsigned;
struct SceKernelModuleInfo {unsigned size;char module_name[28];char path[256];};
int sceKernelGetModuleList(uint8_t,SceUID*,SceSize*);
int sceKernelGetModuleInfo(SceUID,SceKernelModuleInfo*);
