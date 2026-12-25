// Fixed Windows administration choices shared by both XP builds.
static void stringValue(HKEY key, LPCWSTR name, WCHAR *buf, DWORD bytes) {
  DWORD type, size = bytes - sizeof(WCHAR);
  if (RegQueryValueExW(key, name, NULL, &type, (BYTE *)buf, &size) ||
      type != REG_SZ || size % 2)
    size = 0;
  buf[size / 2] = 0;
}
static void inventory(Report *r) {
  static LPCWSTR uninstall =
      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
  HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
  for (unsigned k = 0; k < 2; k++) {
    HKEY root;
    LONG result =
        RegOpenKeyExW(roots[k], uninstall, 0, KEY_ENUMERATE_SUB_KEYS, &root);
    if (result == ERROR_FILE_NOT_FOUND)
      continue;
    if (result) {
      issue(r, L"software");
      continue;
    }
    for (DWORD i = 0; !r->full; i++) {
      WCHAR sub[256], name[256], version[128], publisher[256];
      DWORD len = COUNT(sub);
      result = RegEnumKeyExW(root, i, sub, &len, NULL, NULL, NULL, NULL);
      if (result == ERROR_NO_MORE_ITEMS)
        break;
      if (result) {
        issue(r, L"software");
        break;
      }
      HKEY item;
      if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &item))
        continue;
      stringValue(item, L"DisplayName", name, sizeof(name));
      if (*name) {
        stringValue(item, L"DisplayVersion", version, sizeof(version));
        stringValue(item, L"Publisher", publisher, sizeof(publisher));
        col(r, L"software");
        col(r, name);
        col(r, version);
        col(r, publisher);
        end(r, k ? L"user" : L"machine");
      }
      RegCloseKey(item);
    }
    RegCloseKey(root);
  }
}
static void driverInfo(Report *r, HDEVINFO h, SP_DEVINFO_DATA *dev) {
  HKEY key = SetupDiOpenDevRegKey(h, dev, DICS_FLAG_GLOBAL, 0, DIREG_DRV,
                                  KEY_QUERY_VALUE);
  if (key == INVALID_HANDLE_VALUE)
    return;
  WCHAR desc[256], provider[128], version[96], date[64];
  stringValue(key, L"DriverDesc", desc, sizeof(desc));
  stringValue(key, L"ProviderName", provider, sizeof(provider));
  stringValue(key, L"DriverVersion", version, sizeof(version));
  stringValue(key, L"DriverDate", date, sizeof(date));
  RegCloseKey(key);
  if (*desc) {
    col(r, L"drivers");
    col(r, desc);
    col(r, provider);
    col(r, version);
    end(r, date);
  }
}
static const LPCWSTR explorerKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
static const LPCWSTR preferences[] = {L"ShowInfoTip", L"TaskbarAnimations"};
static const LPCWSTR servicesAllowed[] = {L"Spooler", L"Themes"};
// A missing optional DWORD is represented by 2, so undo can remove a new value.
static BOOL preference(unsigned index, UINT *value, BOOL write) {
  HKEY key;
  if (index >= COUNT(preferences) ||
      RegOpenKeyExW(HKEY_CURRENT_USER, explorerKey, 0,
                    write ? KEY_SET_VALUE : KEY_QUERY_VALUE, &key))
    return FALSE;
  DWORD type = 0, size = sizeof(*value);
  LONG rc;
  if (write)
    rc = *value == 2 ? RegDeleteValueW(key, preferences[index])
                     : RegSetValueExW(key, preferences[index], 0, REG_DWORD,
                                      (BYTE *)value, size);
  else {
    rc = RegQueryValueExW(key, preferences[index], NULL, &type, (BYTE *)value,
                          &size);
    if (rc == ERROR_FILE_NOT_FOUND) {
      *value = 2;
      rc = ERROR_SUCCESS;
    } else if (type != REG_DWORD || size != 4 || *value > 1)
      rc = ERROR_INVALID_DATA;
  }
  RegCloseKey(key);
  return !rc;
}
static BOOL startupMode(unsigned index, UINT *value, BOOL write) {
  if (index >= COUNT(servicesAllowed))
    return FALSE;
  SC_HANDLE manager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
  if (!manager)
    return FALSE;
  SC_HANDLE svc =
      OpenServiceW(manager, servicesAllowed[index],
                   write ? SERVICE_CHANGE_CONFIG : SERVICE_QUERY_CONFIG);
  BOOL ok = FALSE;
  if (svc) {
    if (write)
      ok = (*value == SERVICE_AUTO_START || *value == SERVICE_DEMAND_START) &&
           ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, *value,
                                SERVICE_NO_CHANGE, NULL, NULL, NULL, NULL, NULL,
                                NULL, NULL);
    else {
      QUERY_SERVICE_CONFIGW *cfg = HeapAlloc(GetProcessHeap(), 0, 8192);
      DWORD needed;
      if (cfg) {
        if (QueryServiceConfigW(svc, cfg, 8192, &needed)) {
          *value = cfg->dwStartType;
          ok = *value == SERVICE_AUTO_START || *value == SERVICE_DEMAND_START;
        }
        HeapFree(GetProcessHeap(), 0, cfg);
      }
    }
    CloseServiceHandle(svc);
  }
  CloseServiceHandle(manager);
  return ok;
}
static const LPCWSTR apps[] = {L"notepad.exe", L"calc.exe", L"mspaint.exe"};
static HANDLE managed[3];
static DWORD managedPid[3];
static BOOL CALLBACK closeWindow(HWND w, LPARAM pid) {
  DWORD owner = 0;
  GetWindowThreadProcessId(w, &owner);
  if (owner == (DWORD)pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) {
    if (!PostMessageW(w, WM_SYSCOMMAND, SC_CLOSE, 0))
      return TRUE;
    return FALSE;
  }
  return TRUE;
}
static void manageApp(unsigned i, BOOL closeRequest) {
  if (i >= COUNT(apps))
    return;
  if (managed[i] && WaitForSingleObject(managed[i], 0) == WAIT_OBJECT_0) {
    CloseHandle(managed[i]);
    managed[i] = NULL;
    InterlockedExchange((volatile LONG *)&managedPid[i], 0);
  }
  if (closeRequest) {
    if (managed[i] && WaitForSingleObject(managed[i], 0) == WAIT_TIMEOUT &&
        !EnumWindows(closeWindow, managedPid[i]))
      return;
  } else if (!managed[i]) {
    WCHAR path[MAX_PATH], dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (n && n < MAX_PATH - 24) {
      lstrcpyW(path, dir);
      lstrcatW(path, L"\\");
      lstrcatW(path, apps[i]);
      STARTUPINFOW start;
      ZeroMemory(&start, sizeof(start));
      start.cb = sizeof(start);
      PROCESS_INFORMATION pi;
      if (CreateProcessW(path, NULL, NULL, NULL, FALSE, 0, NULL, dir, &start,
                         &pi)) {
        CloseHandle(pi.hThread);
        managed[i] = pi.hProcess;
        InterlockedExchange((volatile LONG *)&managedPid[i], pi.dwProcessId);
        return;
      }
    }
  }
  MessageBoxW(NULL,
              L"Could not complete the request. Only one instance started here "
              L"can be managed per app.",
              L"RetroBridge", MB_ICONWARNING);
}

// Selection and approval happen on XP. The protocol accepts no installer paths.
#include <commdlg.h>
static void choosePackage(HWND owner) {
  WCHAR path[MAX_PATH] = {0}, root[4], system[MAX_PATH], exe[MAX_PATH],
        line[2 * MAX_PATH + 32];
  OPENFILENAMEW dialog;
  ZeroMemory(&dialog, sizeof(dialog));
  dialog.lStructSize = sizeof(dialog);
  dialog.hwndOwner = owner;
  dialog.lpstrFile = path;
  dialog.nMaxFile = COUNT(path);
  dialog.lpstrTitle = L"Choose a trusted local Windows Installer package";
  dialog.lpstrFilter = L"Windows Installer (*.msi)\0*.msi\0";
  dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                 OFN_DONTADDTORECENT | OFN_EXPLORER;
  if (!GetOpenFileNameW(&dialog))
    return;
  int n = lstrlenW(path);
  lstrcpynW(root, path, 4);
  if (n < 7 || path[1] != ':' || path[2] != '\\' ||
      GetDriveTypeW(root) != DRIVE_FIXED || lstrcmpiW(path + n - 4, L".msi"))
    goto invalid;
  for (int i = 2; i < n; i++)
    if (path[i] == '"' || path[i] == ':')
      goto invalid;
  UINT len = GetSystemDirectoryW(system, MAX_PATH);
  if (!len || len >= MAX_PATH - 20)
    goto invalid;
  wsprintfW(line,
            L"Start Windows Installer for this file? Only install packages you "
            L"trust.\n\n%s",
            path);
  if (MessageBoxW(owner, line, L"RetroBridge - Install software",
                  MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
    return;
  wsprintfW(exe, L"%s\\msiexec.exe", system);
  wsprintfW(line, L"\"%s\" /i \"%s\"", exe, path);
  STARTUPINFOW start;
  ZeroMemory(&start, sizeof(start));
  start.cb = sizeof(start);
  PROCESS_INFORMATION pi;
  if (CreateProcessW(exe, line, NULL, NULL, FALSE, 0, NULL, system, &start,
                     &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return;
  }
invalid:
  MessageBoxW(
      owner,
      L"Select a local .msi file on a fixed drive and check Windows Installer.",
      L"RetroBridge", MB_ICONWARNING);
}
