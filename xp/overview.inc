// Fixed-size XP overview. Only the three meters repaint on timer ticks.
#include "monitor.h"
#include <devguid.h>
#include <setupapi.h>
static HWND meters;
static CpuSample usage;
static int loads[3] = {-1, -1, -1};
static WCHAR amounts[3][64], osName[192], chip[160], graphics[160],
    driveName[160], displayMode[96], processors[80];
static DWORD diskTick;
static int history[3][60], samples, cursor;
static BOOL gotSpecs;
static void deviceName(const GUID *guid, WCHAR *out, DWORD count) {
  HDEVINFO devices = SetupDiGetClassDevsW(guid, NULL, NULL, DIGCF_PRESENT);
  if (devices == INVALID_HANDLE_VALUE)
    return;
  SP_DEVINFO_DATA info;
  info.cbSize = sizeof(info);
  for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &info); i++) {
    DWORD prop = SPDRP_FRIENDLYNAME;
    if (!SetupDiGetDeviceRegistryPropertyW(
            devices, &info, prop, NULL, (BYTE *)out, (count - 1) * 2, NULL) &&
        !SetupDiGetDeviceRegistryPropertyW(devices, &info, SPDRP_DEVICEDESC,
                                           NULL, (BYTE *)out, (count - 1) * 2,
                                           NULL))
      continue;
    out[count - 1] = 0;
    if (*out)
      break;
  }
  SetupDiDestroyDeviceInfoList(devices);
}
static void specs(void) {
  if (gotSpecs)
    return;
  gotSpecs = TRUE;
  OSVERSIONINFOEXW os;
  ZeroMemory(&os, sizeof(os));
  os.dwOSVersionInfoSize = sizeof(os);
  if (GetVersionExW((OSVERSIONINFOW *)&os)) {
    if (os.dwMajorVersion == 5 && os.dwMinorVersion == 1)
      wsprintfW(osName, L"Windows XP %s  %s  (build %lu)",
                (os.wSuiteMask & VER_SUITE_PERSONAL) ? L"Home"
                                                     : L"Professional",
                os.szCSDVersion, os.dwBuildNumber);
    else
      wsprintfW(osName, L"Windows %lu.%lu  %s  (build %lu)", os.dwMajorVersion,
                os.dwMinorVersion, os.szCSDVersion, os.dwBuildNumber);
  }
  HKEY k;
  if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                     L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0,
                     KEY_QUERY_VALUE, &k)) {
    DWORD n = sizeof(chip) - 2, type;
    if (RegQueryValueExW(k, L"ProcessorNameString", NULL, &type, (BYTE *)chip,
                         &n) ||
        type != REG_SZ)
      chip[0] = 0;
    RegCloseKey(k);
  }
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  wsprintfW(processors, L"%lu logical processors  /  %lu-bit Windows",
            si.dwNumberOfProcessors,
            si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL ? 32UL
                                                                      : 64UL);
  deviceName(&GUID_DEVCLASS_DISPLAY, graphics, COUNT(graphics));
  deviceName(&GUID_DEVCLASS_DISKDRIVE, driveName, COUNT(driveName));
  wsprintfW(displayMode, L"%d x %d pixels%s", GetSystemMetrics(SM_CXSCREEN),
            GetSystemMetrics(SM_CYSCREEN),
            GetSystemMetrics(SM_REMOTESESSION) ? L"  /  Remote Desktop" : L"");
}
static void sampleMeters(BOOL forceDisk) {
  loads[0] = sampleCPU(&usage);
  lstrcpyW(amounts[0], loads[0] < 0 ? L"Sampling..." : L"All processors");
  MEMORYSTATUSEX m;
  m.dwLength = sizeof(m);
  loads[1] = -1;
  if (GlobalMemoryStatusEx(&m)) {
    DWORD ram = (DWORD)(m.ullTotalPhys >> 20),
          used = ram - (DWORD)(m.ullAvailPhys >> 20);
    loads[1] = usagePercent(used, ram);
    wsprintfW(amounts[1], L"%lu / %lu MiB", used, ram);
  }
  DWORD now = GetTickCount();
  if (forceDisk || !diskTick || now - diskTick >= 30000) {
    diskTick = now;
    DWORD drives = GetLogicalDrives();
    ULONGLONG capacity = 0, freeSpace = 0;
    for (unsigned i = 0; i < 26; i++)
      if (drives & (1u << i)) {
        WCHAR root[] = L"A:\\";
        root[0] += i;
        ULARGE_INTEGER total, available;
        if (GetDriveTypeW(root) == DRIVE_FIXED &&
            GetDiskFreeSpaceExW(root, NULL, &total, &available)) {
          capacity += total.QuadPart;
          freeSpace += available.QuadPart;
        }
      }
    loads[2] = usagePercent(capacity - freeSpace, capacity);
    DWORD used = (DWORD)((capacity - freeSpace) >> 20),
          total = (DWORD)(capacity >> 20);
    wsprintfW(amounts[2], L"%lu.%lu / %lu.%lu GiB", used / 1024,
              used % 1024 * 10 / 1024, total / 1024, total % 1024 * 10 / 1024);
  }
  for (int i = 0; i < 3; i++)
    history[i][cursor] = loads[i];
  cursor = (cursor + 1) % 60;
  if (samples < 60)
    samples++;
  InvalidateRect(meters, NULL, FALSE);
}
static void drawMeters(HDC dc) {
  fill(dc, (RECT){0, 0, 524, 82}, WHITE);
  LPCWSTR names[] = {L"CPU", L"RAM", L"Fixed disks"};
  for (int i = 0; i < 3; i++) {
    int x = i * 177;
    fill(dc, (RECT){x, 0, x + 170, 82}, RGB(196, 213, 233));
    fill(dc, (RECT){x + 1, 1, x + 169, 81}, RGB(244, 248, 255));
    text(dc, bold, BLUE, x + 10, 6, 97, 20, names[i]);
    WCHAR value[20];
    if (loads[i] >= 0)
      wsprintfW(value, L"%d%%", loads[i]);
    else
      lstrcpyW(value, L"--");
    text(dc, bold, INK, x + 122, 6, 47, 20, value);
    fill(dc, (RECT){x + 10, 29, x + 160, 48}, RGB(219, 231, 245));
    for (int k = 0; k < samples; k++) {
      int v = history[i][(cursor + 59 - k) % 60];
      if (v < 0)
        continue;
      int right = x + 160 - k * 150 / 60;
      fill(dc,
           (RECT){x + 160 - (k + 1) * 150 / 60, 48 - (v * 18 / 100), right, 49},
           RGB(62, 139, 52));
    }
    if (loads[i] > 0)
      shade(dc, x + 10, 51, (150 * loads[i] + 50) / 100, 4, RGB(156, 224, 79),
            RGB(49, 147, 35));
    text(dc, normal, MUTED, x + 10, 55, 154, 24,
         loads[i] < 0 && i ? L"Unavailable" : amounts[i]);
  }
}
static void drawSpecs(HDC dc) {
  LPCWSTR labels[] = {L"Operating system", L"Processor",  L"Architecture",
                      L"Graphics",         L"Disk drive", L"Display"};
  LPCWSTR values[] = {osName,   chip,      processors,
                      graphics, driveName, displayMode};
  text(dc, bold, BLUE, 200, 248, 510, 24, L"Computer specifications");
  for (unsigned i = 0; i < COUNT(labels); i++) {
    int y = 276 + 28 * i;
    fill(dc, (RECT){200, y, 724, y + 1}, RGB(216, 227, 243));
    text(dc, bold, INK, 206, y, 133, 28, labels[i]);
    text(dc, normal, INK, 343, y, 380, 28,
         *values[i] ? values[i] : L"Unavailable");
  }
}
