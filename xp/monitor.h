#pragma once
#include <windows.h>
typedef struct {
  ULONGLONG total, idle;
  DWORD tick;
  int percent;
} CpuSample;
static inline ULONGLONG ticks(FILETIME t) {
  return ((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime;
}
// XP SP2+. Kernel already includes idle. Scale before dividing on 32-bit XP.
static inline int usagePercent(ULONGLONG used, ULONGLONG total) {
  if (!total || used > total)
    return -1;
  while (total > 40000000) {
    used >>= 1;
    total >>= 1;
  }
  return ((DWORD)used * 100 + (DWORD)total / 2) / (DWORD)total;
}
static inline int sampleCPU(CpuSample *s) {
  FILETIME idle, kernel, user;
  DWORD now = GetTickCount();
  if (!GetSystemTimes(&idle, &kernel, &user))
    return -1;
  if (s->total && now - s->tick < 250)
    return s->percent;
  ULONGLONG all = ticks(kernel) + ticks(user), rest = ticks(idle);
  ULONGLONG delta = all - s->total, unused = rest - s->idle;
  s->percent = s->total && now - s->tick < 10000 && unused <= delta
                   ? usagePercent(delta - unused, delta)
                   : -1;
  s->total = all;
  s->idle = rest;
  s->tick = now;
  return s->percent;
}
