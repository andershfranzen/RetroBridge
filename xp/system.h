#pragma once
#include <windows.h>
#define RB_REPORT_CHARS 262144
#include "monitor.h"
BOOL systemSection(WCHAR *out, int section, CpuSample *cpuSample);
void showSystem(void);
BOOL systemKeys(MSG *msg);
BOOL queueSystem(HWND owner, DWORD id, DWORD before, DWORD after);
void confirmSystem(HWND owner);
void setAppPair(const BYTE *id);

void systemPage(HWND parent, BOOL visible);
