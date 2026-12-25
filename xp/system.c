#define WINVER 0x0501
#define _WIN32_WINNT 0x0501
#define UNICODE
#include "system.h"
#include "monitor.h"
#include <cfgmgr32.h>
#include <commctrl.h>
#include <psapi.h>
#include <setupapi.h>
#include <tlhelp32.h>
#include <winsvc.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
// Each caller owns its buffer. Sanitize delimiters inside XP-provided strings.
typedef struct {
  WCHAR *data;
  DWORD used;
  BOOL full;
} Report;
static void field(Report *r, LPCWSTR value, WCHAR sep) {
  if (r->full)
    return;
  while (*value) {
    if (r->used >= RB_REPORT_CHARS - 3) {
      r->full = TRUE;
      return;
    }
    r->data[r->used++] = *value < 32 ? L' ' : *value;
    value++;
  }
  if (r->used >= RB_REPORT_CHARS - 2) {
    r->full = TRUE;
    return;
  }
  r->data[r->used++] = sep;
  r->data[r->used] = 0;
}
static void col(Report *r, LPCWSTR s) { field(r, s, '\t'); }
static void end(Report *r, LPCWSTR s) { field(r, s, '\n'); }
static void num(Report *r, DWORD n, BOOL last) {
  WCHAR tmp[24];
  wsprintfW(tmp, L"%lu", n);
  field(r, tmp, last ? '\n' : '\t');
}
static void metric(Report *r, LPCWSTR key, DWORD value) {
  col(r, L"system");
  col(r, key);
  num(r, value, TRUE);
}
static void issue(Report *r, LPCWSTR section) {
  col(r, L"unavailable");
  end(r, section);
}
static void registry(Report *r) {
  static const struct {
    LPCWSTR key, name;
  } items[] = {
      {L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName"},
      {L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CSDVersion"},
      {L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
       L"CurrentBuildNumber"},
      {L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
       L"ProcessorNameString"},
      {L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BaseBoardProduct"},
      {L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BIOSVersion"},
      {L"SYSTEM\\CurrentControlSet\\Control\\Windows", L"CSDVersion"},
      {L"SYSTEM\\CurrentControlSet\\Control\\CrashControl", L"AutoReboot"},
      {L"SYSTEM\\CurrentControlSet\\Control\\CrashControl",
       L"CrashDumpEnabled"},
      {L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory "
       L"Management",
       L"LargeSystemCache"}};
  for (unsigned i = 0; i < COUNT(items); i++) {
    HKEY key;
    DWORD type, size;
    WCHAR buf[512];
    size = sizeof(buf) - 2;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, items[i].key, 0, KEY_QUERY_VALUE,
                      &key))
      continue;
    LONG result =
        RegQueryValueExW(key, items[i].name, NULL, &type, (BYTE *)buf, &size);
    RegCloseKey(key);
    if (result || !((type == REG_SZ && size % 2 == 0) ||
                    (type == REG_DWORD && size == 4)))
      continue;
    buf[size / 2] = 0;
    col(r, L"registry");
    col(r, items[i].key);
    col(r, items[i].name);
    if (type == REG_DWORD) {
      DWORD v;
      CopyMemory(&v, buf, 4);
      col(r, L"REG_DWORD");
      num(r, v, TRUE);
    } else {
      col(r, L"REG_SZ");
      end(r, buf);
    }
  }
}
static void tasks(Report *r) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32W p;
  p.dwSize = sizeof(p);
  if (snap == INVALID_HANDLE_VALUE) {
    issue(r, L"tasks");
    return;
  }
  if (Process32FirstW(snap, &p)) {
    do {
      col(r, L"tasks");
      num(r, p.th32ProcessID, FALSE);
      num(r, p.th32ParentProcessID, FALSE);
      num(r, p.cntThreads, FALSE);
      end(r, p.szExeFile);
    } while (!r->full && Process32NextW(snap, &p));
    if (GetLastError() != ERROR_NO_MORE_FILES)
      issue(r, L"tasks");
  } else
    issue(r, L"tasks");
  CloseHandle(snap);
}
static void services(Report *r) {
  SC_HANDLE h = OpenSCManagerW(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE);
  if (!h) {
    issue(r, L"services");
    return;
  }
  DWORD bytes = 65536, need, count, resume = 0;
  BYTE *buf = HeapAlloc(GetProcessHeap(), 0, bytes);
  BOOL ok = FALSE;
  while (buf && !r->full) {
    count = 0;
    ok = EnumServicesStatusExW(h, SC_ENUM_PROCESS_INFO, SERVICE_WIN32,
                               SERVICE_STATE_ALL, buf, bytes, &need, &count,
                               &resume, NULL);
    if (!ok && (GetLastError() != ERROR_MORE_DATA || !count))
      break;
    ENUM_SERVICE_STATUS_PROCESSW *s = (void *)buf;
    for (DWORD i = 0; i < count; i++) {
      col(r, L"services");
      col(r, s[i].lpServiceName);
      col(r, s[i].lpDisplayName);
      num(r, s[i].ServiceStatusProcess.dwCurrentState, FALSE);
      num(r, s[i].ServiceStatusProcess.dwProcessId, TRUE);
    }
    if (ok)
      break;
  }
  if (!ok)
    issue(r, L"services");
  if (buf)
    HeapFree(GetProcessHeap(), 0, buf);
  CloseServiceHandle(h);
}
#include "admin.inc"
static void devices(Report *r, int section) {
  HDEVINFO h =
      SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_PRESENT | DIGCF_ALLCLASSES);
  if (h == INVALID_HANDLE_VALUE) {
    issue(r, L"devices");
    return;
  }
  SP_DEVINFO_DATA dev;
  dev.cbSize = sizeof(dev);
  for (DWORD i = 0; !r->full; i++) {
    if (!SetupDiEnumDeviceInfo(h, i, &dev)) {
      if (GetLastError() != ERROR_NO_MORE_ITEMS)
        issue(r, L"devices");
      break;
    }
    if (section != 2)
      driverInfo(r, h, &dev);
    if (section == 7)
      continue;
    ULONG status, problem;
    col(r, L"devices");
    if (CM_Get_DevNode_Status(&status, &problem, dev.DevInst, 0) == CR_SUCCESS)
      num(r, problem, FALSE);
    else
      col(r, L"");
    DWORD props[] = {SPDRP_CLASS, SPDRP_DEVICEDESC, SPDRP_SERVICE};
    for (unsigned k = 0; k < COUNT(props); k++) {
      WCHAR buf[512];
      if (!SetupDiGetDeviceRegistryPropertyW(
              h, &dev, props[k], NULL, (BYTE *)buf, sizeof(buf) - 2, NULL))
        buf[0] = 0;
      buf[511] = 0;
      field(r, buf, k == 2 ? '\n' : '\t');
    }
  }
  SetupDiDestroyDeviceInfoList(h);
}
static const struct {
  LPCWSTR name;
  UINT get, set, max;
} settings[] = {
    {L"menu_delay_ms", SPI_GETMENUSHOWDELAY, SPI_SETMENUSHOWDELAY, 1000},
    {L"keyboard_delay", SPI_GETKEYBOARDDELAY, SPI_SETKEYBOARDDELAY, 3},
    {L"keyboard_speed", SPI_GETKEYBOARDSPEED, SPI_SETKEYBOARDSPEED, 31},
    {L"drag_full_windows", SPI_GETDRAGFULLWINDOWS, SPI_SETDRAGFULLWINDOWS, 1},
    {L"ShowInfoTip", 0, 0, 2},
    {L"TaskbarAnimations", 0, 0, 2},
    {L"Spooler_start", 0, 0, 3},
    {L"Themes_start", 0, 0, 3}};
static BOOL current(unsigned i, UINT *v) {
  *v = 0;
  if (i >= 6)
    return startupMode(i - 6, v, FALSE);
  if (i >= 4)
    return preference(i - 4, v, FALSE);
  return i < COUNT(settings) && SystemParametersInfoW(settings[i].get, 0, v, 0);
}

static BOOL update(unsigned i, UINT v) {
  if (i >= 6)
    return startupMode(i - 6, &v, TRUE);
  if (i >= 4)
    return preference(i - 4, &v, TRUE);
  return SystemParametersInfoW(settings[i].set, v, NULL,
                               SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}
// Single-threaded TLS worker and the window thread use separate sampling state.
BOOL systemSection(WCHAR *out, int section, CpuSample *cpuSample) {
  Report r = {out, 0, FALSE};
  end(&r, L"RB-SYSTEM-1");
  if (section < 0 || section == 4) {
    int busy = sampleCPU(cpuSample);
    if (busy >= 0)
      metric(&r, L"cpu_load_percent", busy);
    FILETIME born, exited, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &born, &exited, &kernel, &user)) {
      // Fixed-point units avoid software 64-bit division on XP x86.
      metric(&r, L"bridge_cpu_1024ticks", (DWORD)((ticks(kernel) + ticks(user)) >> 10));
      metric(&r, L"bridge_instance", born.dwLowDateTime);
    }
    PROCESS_MEMORY_COUNTERS proc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &proc, sizeof(proc)))
      metric(&r, L"bridge_working_set_kib", (DWORD)(proc.WorkingSetSize >> 10));
    MEMORYSTATUSEX mem;
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
      metric(&r, L"used_mib",
             (DWORD)((mem.ullTotalPhys - mem.ullAvailPhys) >> 20));
      metric(&r, L"ram_mib", (DWORD)(mem.ullTotalPhys >> 20));
      metric(&r, L"available_mib", (DWORD)(mem.ullAvailPhys >> 20));
      metric(&r, L"memory_load_percent", mem.dwMemoryLoad);
    } else
      issue(&r, L"memory");
    SYSTEM_INFO cpu;
    GetSystemInfo(&cpu);
    metric(&r, L"logical_processors", cpu.dwNumberOfProcessors);
    metric(&r, L"tick_seconds_mod_49_days", GetTickCount() / 1000);
    metric(&r, L"width", GetSystemMetrics(SM_CXSCREEN));
    metric(&r, L"height", GetSystemMetrics(SM_CYSCREEN));
    for (unsigned i = 0; i < COUNT(settings); i++) {
      UINT v;
      if (current(i, &v))
        metric(&r, settings[i].name, v);
    }
  }
  if (section < 0 || section == 5) {
    DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; i++)
      if (drives & (1u << i)) {
        WCHAR path[] = L"A:\\";
        path[0] += i;
        ULARGE_INTEGER total, freeBytes;
        if (GetDriveTypeW(path) == DRIVE_FIXED &&
            GetDiskFreeSpaceExW(path, &freeBytes, &total, NULL)) {
          col(&r, L"disks");
          col(&r, path);
          num(&r, (DWORD)(total.QuadPart >> 20), FALSE);
          num(&r, (DWORD)(freeBytes.QuadPart >> 20), TRUE);
        }
      }
  }
  if (section < 0 || section == 6)
    inventory(&r);
  if (section < 0 || section == 3)
    registry(&r);
  if (section < 0 || section == 0)
    tasks(&r);
  if (section < 0 || section == 1)
    services(&r);
  if (section < 0 || section == 2 || section == 7)
    devices(&r, section);
  end(&r, L"END");
  return !r.full;
}

static const struct {
  LPCWSTR title, exe, arg;
} tools[] = {{L"Task Manager", L"taskmgr.exe", NULL},
             {L"Registry Editor", L"regedit.exe", NULL},
             {L"Command Prompt", L"cmd.exe", L"/D"},
             {L"Control Panel", L"control.exe", NULL},
             {L"Services", L"mmc.exe", L"services.msc"},
             {L"Device Manager", L"mmc.exe", L"devmgmt.msc"},
             {L"Event Viewer", L"mmc.exe", L"eventvwr.msc"},
             {L"System Properties", L"control.exe", L"sysdm.cpl"},
             {L"Add / Remove", L"control.exe", L"appwiz.cpl"},
             {L"Disk Manager", L"mmc.exe", L"diskmgmt.msc"},
             {L"Date and Time", L"control.exe", L"timedate.cpl"},
             {L"Display", L"control.exe", L"desk.cpl"}};
static HWND panel, view, category, note;
static WCHAR report[RB_REPORT_CHARS];
static void launch(unsigned i) {
  WCHAR exe[MAX_PATH], dir[MAX_PATH], line[2 * MAX_PATH + 64];
  UINT n = GetSystemDirectoryW(dir, MAX_PATH);
  if (!n || n >= MAX_PATH - 24)
    return;
  if (i == 1) {
    n = GetWindowsDirectoryW(exe, MAX_PATH);
    if (!n || n >= MAX_PATH - 24)
      return;
  } else
    lstrcpyW(exe, dir);
  lstrcatW(exe, L"\\");
  lstrcatW(exe, tools[i].exe);
  wsprintfW(line, L"\"%s\" %s", exe, tools[i].arg ? tools[i].arg : L"");
  STARTUPINFOW start;
  ZeroMemory(&start, sizeof(start));
  start.cb = sizeof(start);
  PROCESS_INFORMATION pi;
  if (CreateProcessW(exe, line, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL,
                     dir, &start, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  } else
    MessageBoxW(panel, L"Windows could not open this tool.", tools[i].title,
                MB_ICONWARNING);
}
static const struct {
  LPCWSTR title, key, labels[4];
  int widths[4];
} pages[] = {
    {L"Running tasks",
     L"tasks",
     {L"PID", L"Parent", L"Threads", L"Image"},
     {72, 72, 72, 350}},
    {L"Windows services",
     L"services",
     {L"Name", L"Display name", L"State", L"PID"},
     {125, 265, 100, 72}},
    {L"Device Manager",
     L"devices",
     {L"Problem", L"Class", L"Device", L"Service"},
     {70, 95, 295, 100}},
    {L"Registry (HKLM)",
     L"registry",
     {L"Key", L"Name", L"Type", L"Value"},
     {245, 170, 96, 310}},
    {L"Memory and display", L"system", {L"Metric", L"Value"}, {300, 270}},
    {L"Fixed disks",
     L"disks",
     {L"Drive", L"Total MiB", L"Available MiB"},
     {130, 190, 190}},
    {L"Installed programs",
     L"software",
     {L"Program", L"Version", L"Publisher", L"Scope"},
     {210, 105, 182, 75}},
    {L"Installed drivers",
     L"drivers",
     {L"Driver", L"Provider", L"Version", L"Date"},
     {210, 145, 130, 100}}};
static void render(void) {
  int p = (int)SendMessageW(category, CB_GETCURSEL, 0, 0);
  if (p < 0 || p >= (int)COUNT(pages))
    return;
  SendMessageW(view, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(view);
  while (ListView_DeleteColumn(view, 0)) {
  }
  for (int i = 0; i < 4 && pages[p].labels[i]; i++) {
    LVCOLUMNW c;
    c.mask = LVCF_WIDTH | LVCF_TEXT;
    c.pszText = (LPWSTR)pages[p].labels[i];
    c.cx = pages[p].widths[i];
#ifndef STANDALONE
    c.cx = c.cx * 85 / 100;
#endif
    ListView_InsertColumn(view, i, &c);
  }
  int row = 0;
  WCHAR *s = report;
  while (*s) {
    WCHAR *line = s;
    while (*s && *s != '\n')
      s++;
    if (!*s)
      break;
    int n = lstrlenW(pages[p].key);
    if (s - line > n && line[n] == '\t' &&
        CompareStringW(LOCALE_INVARIANT, 0, line, n, pages[p].key, n) ==
            CSTR_EQUAL) {
      WCHAR *v = line + n + 1;
      for (int k = 0; k < 4 && v <= s; k++) {
        WCHAR *t = v;
        while (t < s && *t != '\t')
          t++;
        WCHAR save = *t;
        *t = 0;
        LPCWSTR states[] = {L"Unknown", L"Stopped",  L"Starting", L"Stopping",
                            L"Running", L"Resuming", L"Pausing",  L"Paused"};
        LPWSTR label = v;
        if (p == 1 && k == 2 && t - v == 1 && *v >= '0' && *v <= '7')
          label = (LPWSTR)states[*v - '0'];
        LVITEMW item;
        ZeroMemory(&item, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.iSubItem = k;
        item.pszText = label;
        if (!k)
          ListView_InsertItem(view, &item);
        else
          ListView_SetItem(view, &item);
        *t = save;
        v = t + 1;
      }
      row++;
    }
    s++;
  }
  SendMessageW(view, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(view, NULL, TRUE);
  WCHAR message[120];
  wsprintfW(message, L"%d entries", row);
  SetWindowTextW(note, message);
}
static void refresh(void) {
  HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
  static CpuSample cpu;
#ifdef STANDALONE
  int selection = -1;
#else
  int selection = (int)SendMessageW(category, CB_GETCURSEL, 0, 0);
#endif
  BOOL ok = systemSection(report, selection, &cpu);
  SetCursor(old);
  if (!ok)
    report[0] = 0;
  render();
  if (!ok)
    SetWindowTextW(note, L"Snapshot exceeds the size limit.");
}
#ifndef STANDALONE
static HWND sessionButton;
static BYTE pairedId[32];
static volatile LONG pairReady;
void setAppPair(const BYTE *id) {
  CopyMemory(pairedId, id, sizeof(pairedId));
  InterlockedExchange(&pairReady, 1);
}
static const WCHAR prefs[] = L"Software\\RetroBridge\\Community";
static const WCHAR allowed[] = L"ApprovedAppPair";
static BOOL appSession(void) {
  if (!InterlockedCompareExchange(&pairReady, 0, 0))
    return FALSE;
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, prefs, 0, KEY_QUERY_VALUE, &key))
    return FALSE;
  BYTE saved[32];
  DWORD type = 0, n = sizeof(saved);
  LONG rc = RegQueryValueExW(key, allowed, NULL, &type, saved, &n);
  RegCloseKey(key);
  if (rc || type != REG_BINARY || n != sizeof(saved))
    return FALSE;
  for (unsigned i = 0; i < sizeof(saved); i++)
    if (saved[i] != pairedId[i])
      return FALSE;
  return TRUE;
}
static void sessionLabel(void) {
  SetWindowTextW(sessionButton, appSession()
                                    ? L"Revoke app access"
                                    : L"Developer mode - allow apps...");
}
static void toggleSession(void) {
  BOOL revoke = appSession();
  if (!InterlockedCompareExchange(&pairReady, 0, 0)) {
    MessageBoxW(panel, L"Wait for the paired connection to initialize.",
                L"RetroBridge", MB_ICONWARNING);
    return;
  }
  if (!revoke &&
      MessageBoxW(panel,
                  L"Allow the paired computer to open and request normal close "
                  L"of Notepad, Calculator and Paint without prompts? This "
                  L"survives restarts until you select Revoke app access.",
                  L"RetroBridge - Developer mode",
                  MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
    return;
  HKEY key;
  LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, prefs, 0, NULL, 0, KEY_SET_VALUE,
                            NULL, &key, NULL);
  if (!rc) {
    rc = revoke ? RegDeleteValueW(key, allowed)
                : RegSetValueExW(key, allowed, 0, REG_BINARY, pairedId,
                                 sizeof(pairedId));
    RegCloseKey(key);
  }
  if (rc || appSession() == revoke)
    MessageBoxW(panel,
                L"Could not update app access. Check the current permission "
                L"before continuing.",
                L"RetroBridge", MB_ICONWARNING);
  sessionLabel();
}
#endif

// One pending request. Never pass a cross-process pointer in a window message.
static volatile LONG busy;
static DWORD action, expected, proposed, created;
BOOL queueSystem(HWND owner, DWORD id, DWORD before, DWORD after) {
  UINT v;
  if (id < COUNT(tools) || (id >= 200 && id <= 206)) {
    if (before || after)
      return FALSE;
  } else if (id < 100 || id - 100 >= COUNT(settings) ||
             (id >= 106 && after < 2) || after > settings[id - 100].max ||
             after == before || !current(id - 100, &v) || v != before)
    return FALSE;
  if (InterlockedCompareExchange(&busy, 1, 0))
    return FALSE;
  action = id;
  expected = before;
  proposed = after;
  created = GetTickCount();
  InterlockedExchange(&busy, 2);
  if (PostMessageW(owner, WM_APP + 21, 0, 0))
    return TRUE;
  InterlockedExchange(&busy, 0);
  return FALSE;
}
void confirmSystem(HWND owner) {
  if (InterlockedCompareExchange(&busy, 3, 2) != 2)
    return;
  WCHAR prompt[384];
  unsigned i = action - 100;
#ifndef STANDALONE
  if (action >= 200 && action < 206 && appSession() &&
      GetTickCount() - created <= 60000) {
    manageApp((action - 200) % 3, action >= 203);
    InterlockedExchange(&busy, 0);
    return;
  }
#endif
  if (action == 206)
    lstrcpyW(prompt, L"Open the local Windows Installer file picker? Select "
                     L"and confirm a trusted package yourself.");
  else if (action >= 200)
    wsprintfW(prompt,
              L"%s %s? Only instances opened here can be closed. Unsaved "
              L"documents may prompt.",
              action >= 203 ? L"Request closing" : L"Open",
              apps[(action - 200) % 3]);
  else if (action >= 106)
    wsprintfW(
        prompt,
        L"Change %s service startup from %s to %s? This affects future starts.",
        servicesAllowed[action - 106], expected == 2 ? L"Automatic" : L"Manual",
        proposed == 2 ? L"Automatic" : L"Manual");
  else if (action >= 104)
    wsprintfW(
        prompt,
        L"Change Explorer %s from %s to %s? May require signing in again.",
        preferences[action - 104],
        expected == 2 ? L"default"
        : expected    ? L"on"
                      : L"off",
        proposed == 2 ? L"default"
        : proposed    ? L"on"
                      : L"off");
  else if (action < COUNT(tools))
    wsprintfW(prompt,
              L"A request asks to open %s on this desktop. "
              L"Allow?",
              tools[action].title);
  else
    wsprintfW(prompt,
              L"A request asks to change %s from %lu to %lu "
              L"for this Windows user. Save this change?",
              settings[i].name, expected, proposed);
  if (MessageBoxW(owner, prompt,
#ifdef STANDALONE
                  L"Unverified shared file - Review before accepting"
#else
                  L"RetroBridge - Approve within 60 seconds"
#endif
                  ,
                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION |
                      MB_SETFOREGROUND) == IDYES) {
    UINT v;
    if (GetTickCount() - created > 60000)
      MessageBoxW(owner, L"Request expired.", L"RetroBridge", MB_ICONWARNING);
    else if (action == 206)
      choosePackage(owner);
    else if (action >= 200)
      manageApp((action - 200) % 3, action >= 203);
    else if (action < COUNT(tools))
      launch(action);
    else if (!current(i, &v) || v != expected || !update(i, proposed) ||
             !current(i, &v) || v != proposed)
      MessageBoxW(owner,
                  L"Setting changed or update could not be verified. Refresh "
                  L"System tools.",
                  L"RetroBridge", MB_ICONWARNING);
    if (panel && IsWindowVisible(panel))
      refresh();
  }
  InterlockedExchange(&busy, 0);
}
#ifdef STANDALONE
static BOOL sibling(WCHAR *path, LPCWSTR leaf) {
  DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
  if (!n || n >= MAX_PATH)
    return FALSE;
  while (n && path[n - 1] != L'\\')
    n--;
  if (!n || n > MAX_PATH - 30)
    return FALSE;
  lstrcpyW(path + n, leaf);
  return TRUE;
}
// Explicit import only. A shared file is untrusted, even on a paired machine.
static void review(void) {
  WCHAR path[MAX_PATH];
  if (!sibling(path, L"RetroBridge-Request.rbr"))
    return;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  DWORD words[5], n;
  BOOL ok = f != INVALID_HANDLE_VALUE &&
            ReadFile(f, words, sizeof(words), &n, NULL) && n == 16 &&
            words[0] == 0x31524252;
  if (f != INVALID_HANDLE_VALUE)
    CloseHandle(f);
  if (!ok || !queueSystem(panel, words[1], words[2], words[3]))
    MessageBoxW(panel,
                L"No valid request beside SystemTools.exe, or the current "
                L"value changed.",
                L"RetroBridge", MB_ICONWARNING);
}
static void publish(void) {
  if (MessageBoxW(
          panel,
          L"Save task names, services, device status, selected registry "
          L"settings and system statistics to RetroBridge-System.rbs beside "
          L"this program? Anyone with access to that folder can read it.",
          L"Export system snapshot",
          MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
    return;
  refresh();
  if (!report[0])
    return;
  WCHAR path[MAX_PATH];
  if (!sibling(path, L"RetroBridge-System.rbs"))
    return;
  HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
  DWORD size = lstrlenW(report) * 2, wrote;
  BOOL ok = f != INVALID_HANDLE_VALUE &&
            WriteFile(f, report, size, &wrote, NULL) && size == wrote;
  if (f != INVALID_HANDLE_VALUE)
    CloseHandle(f);
  SetWindowTextW(note, ok ? L"Snapshot saved" : L"Could not save snapshot.");
}
#endif
static HWND child(LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w,
                  int h, int id) {
  HWND c =
      CreateWindowExW(0, cls, title, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                      panel, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
  return c;
}
static LRESULT CALLBACK systemProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_CREATE:
    panel = w;
#ifdef STANDALONE
    child(L"STATIC", L"Windows administration", 0, 14, 12, 180, 18, 0);
    for (unsigned i = 0; i < COUNT(tools); i++)
      child(L"BUTTON", tools[i].title, WS_TABSTOP, 10 + 151 * (i % 4),
            34 + 31 * (i / 4), 147, 27, 100 + i);
    category = child(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST, 14, 140,
                     175, 200, 2);
#else
    for (unsigned i = 0; i < COUNT(tools); i++)
      child(L"BUTTON", tools[i].title, WS_TABSTOP, 132 * (i % 4), 27 * (i / 4),
            128, 25, 100 + i);
    category = child(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST, 0, 89,
                     181, 250, 2);
#endif
    for (unsigned i = 0; i < COUNT(pages); i++)
      SendMessageW(category, CB_ADDSTRING, 0, (LPARAM)pages[i].title);
    SendMessageW(category, CB_SETCURSEL, 0, 0);
#ifdef STANDALONE
    child(L"BUTTON", L"Refresh", WS_TABSTOP, 197, 138, 80, 25, 3);
    child(L"BUTTON", L"Export snapshot...", WS_TABSTOP, 284, 138, 130, 25, 4);
    child(L"BUTTON", L"Review request...", WS_TABSTOP, 422, 138, 182, 25, 6);
    note = child(L"STATIC", L"", 0, 200, 12, 405, 18, 0);
    view = child(WC_LISTVIEWW, L"",
                 WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS |
                     LVS_NOSORTHEADER,
                 10, 172, 600, 232, 5);
#else
    child(L"BUTTON", L"Refresh", WS_TABSTOP, 187, 87, 78, 25, 3);
    note =
        child(L"STATIC", L"", SS_CENTERIMAGE | SS_RIGHT, 272, 87, 249, 25, 0);
    view = child(WC_LISTVIEWW, L"",
                 WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS |
                     LVS_NOSORTHEADER,
                 0, 118, 524, 144, 5);
    sessionButton = child(L"BUTTON", L"", WS_TABSTOP, 0, 269, 208, 27, 7);
    child(L"BUTTON", L"Install MSI...", WS_TABSTOP, 215, 269, 114, 27, 8);
    sessionLabel();
#endif
    ListView_SetExtendedListViewStyle(
        view, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
#ifdef STANDALONE
    PostMessageW(w, WM_COMMAND, 3, 0);
#endif
    return 0;

#ifndef STANDALONE
  case WM_ACTIVATE:
    if (sessionButton && LOWORD(wp) != WA_INACTIVE)
      sessionLabel();
    break;
#endif
  case WM_COMMAND:
#ifndef STANDALONE
    if (LOWORD(wp) == 7)
      toggleSession();
    if (LOWORD(wp) == 8)
      choosePackage(w);
#endif
    if (LOWORD(wp) >= 100 && LOWORD(wp) < 100 + COUNT(tools))
      launch(LOWORD(wp) - 100);
    if (LOWORD(wp) == 2 && HIWORD(wp) == CBN_SELCHANGE)
      refresh();
    if (LOWORD(wp) == 3)
      refresh();
#ifdef STANDALONE
    if (LOWORD(wp) == 6)
      review();
    if (LOWORD(wp) == 4)
      publish();
#endif
    return 0;
  case WM_APP + 21:
    confirmSystem(w);
    return 0;
  case WM_DESTROY:

#ifndef STANDALONE
    sessionButton = NULL;
#endif
    panel = NULL;
#ifdef STANDALONE
    PostQuitMessage(0);
#endif
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
#ifndef STANDALONE
void systemPage(HWND parent, BOOL visible) {
  if (!visible) {
    if (panel)
      ShowWindow(panel, SW_HIDE);
    return;
  }
  if (!panel) {
    WNDCLASSW c = {0};
    c.lpfnWndProc = systemProc;
    c.hInstance = GetModuleHandleW(NULL);
    c.hCursor = LoadCursor(NULL, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = L"RBIntegratedTools";
    RegisterClassW(&c);
    if (!CreateWindowExW(WS_EX_CONTROLPARENT, c.lpszClassName, L"",
                         WS_CHILD | WS_CLIPCHILDREN, 200, 154, 524, 298, parent,
                         NULL, c.hInstance, NULL))
      return;
  }
  sessionLabel();
  ShowWindow(panel, SW_SHOW);
  refresh();
}
#else
void showSystem(void) {
  if (panel) {
    ShowWindow(panel, SW_RESTORE);
    SetForegroundWindow(panel);
    return;
  }
  INITCOMMONCONTROLSEX init = {sizeof(init), ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&init);
  WNDCLASSW c;
  ZeroMemory(&c, sizeof(c));
  c.lpfnWndProc = systemProc;
  c.hInstance = GetModuleHandleW(NULL);
  c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
  c.hCursor = LoadCursor(NULL, IDC_ARROW);
  c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  c.lpszClassName = L"RBSystemPanel";
  RegisterClassW(&c);
  DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, 620, 416};
  AdjustWindowRect(&r, style, FALSE);
  CreateWindowW(c.lpszClassName, L"RetroBridge  -  System tools",
                style | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                r.right - r.left, r.bottom - r.top, NULL, NULL, c.hInstance,
                NULL);
  if (panel)
    SetWindowPos(panel, NULL, 0, 0, r.right - r.left, r.bottom - r.top,
                 SWP_NOMOVE | SWP_NOZORDER);
}
#endif
BOOL systemKeys(MSG *m) { return panel && IsDialogMessageW(panel, m); }
#ifdef STANDALONE
void entry(void) {
  showSystem();
  if (!panel)
    ExitProcess(1);
  MSG m;
  while (GetMessageW(&m, NULL, 0, 0) > 0)
    if (!systemKeys(&m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  ExitProcess(0);
}
#endif
