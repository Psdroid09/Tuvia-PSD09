#ifndef VT_TEST_LOG_RTC_H
#define VT_TEST_LOG_RTC_H
typedef struct { int year, month, day, hour, minute, second, microsecond; } SceDateTime;
int sceRtcGetCurrentClockLocalTime(SceDateTime *time);
#endif
