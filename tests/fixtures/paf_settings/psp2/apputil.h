#pragma once
struct SceAppUtilInitParam { int reserved; };
struct SceAppUtilBootParam { int reserved; };
int sceAppUtilInit(SceAppUtilInitParam*,SceAppUtilBootParam*);
