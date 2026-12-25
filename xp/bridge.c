#define WINVER 0x0501
#define _WIN32_WINNT 0x0501
#define _WIN32_IE 0x0600
#define UNICODE
#define _UNICODE
#define COBJMACROS
#include "link.h"
#include "system.h"
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#ifndef TEST_BUILD
#define SHARE L"\\\\tsclient\\Transfe"
#else
#define SHARE L"C:\\Transfer"
#endif
#define TITLE L"RetroBridge"
#define PULSE SHARE L"\\.retrobridge-link"
#define CALLBACK_MSG (WM_APP + 1)
#define STATUS_MSG (WM_APP + 2)

static NOTIFYICONDATAW tray;
static volatile LONG working;
static BOOL linked;
static UINT taskbar;

static BOOL append(WCHAR *path, LPCWSTR suffix) {
  if (lstrlenW(path) + lstrlenW(suffix) >= MAX_PATH)
    return FALSE;
  lstrcatW(path, suffix);
  return TRUE;
}
static BOOL signalHost(void) {
  // Leave only a freshness marker, never a command or credentials.
  HANDLE h = CreateFileW(PULSE, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return FALSE;
  DWORD wrote = 0;
  BOOL ok = WriteFile(h, "RB1\n", 4, &wrote, NULL) && wrote == 4;
  CloseHandle(h);
  return ok;
}
static DWORD WINAPI probe(LPVOID window) {
  // Only an RDP session can provide the redirected drive.
#ifdef TEST_BUILD
  BOOL ok = signalHost();
#else
  BOOL ok = GetSystemMetrics(SM_REMOTESESSION) && signalHost();
#endif
  PostMessageW((HWND)window, STATUS_MSG, ok, 0);
  InterlockedExchange(&working, 0);
  return 0;
}
static void check(HWND window) {
  if (InterlockedExchange(&working, 1))
    return;
  HANDLE t = CreateThread(NULL, 0, probe, window, 0, NULL);
  if (t)
    CloseHandle(t);
  else
    InterlockedExchange(&working, 0);
}
BOOL sendFile(LPCWSTR path) {
  DWORD attr = GetFileAttributesW(path);
  if (attr == INVALID_FILE_ATTRIBUTES ||
      (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
    return FALSE;
  LPCWSTR name = path;
  for (LPCWSTR s = path; *s; s++)
    if (*s == L'\\' || *s == L'/')
      name = s + 1;
  WCHAR target[MAX_PATH];
#ifdef TEST_BUILD
  lstrcpyW(target, SHARE L"\\");
#else
  if (!rbFolder(target, L"\\Outbox") || !append(target, L"\\"))
    return FALSE;
#endif
  if (!*name || *name == L'.' || !lstrcmpiW(name, L"RetroBridge.exe") ||
      !lstrcmpiW(name, L"RetroBridge.pair") || !lstrcmpiW(name, L"RetroBridge.key") || !append(target, name))
    return FALSE;
#ifdef TEST_BUILD
  return CopyFileW(path, target, TRUE);
#else
  WCHAR temp[MAX_PATH], root[MAX_PATH], sent[MAX_PATH];
  if (!rbFolder(root, L"") || !rbFolder(sent, L"\\Sent") ||
      !append(sent, L"\\") || !append(sent, name) ||
      GetFileAttributesW(sent) != INVALID_FILE_ATTRIBUTES ||
      !GetTempFileNameW(root, L"rbt", 0, temp))
    return FALSE;
  if (CopyFileW(path, temp, FALSE) && MoveFileW(temp, target))
    return TRUE;
  DeleteFileW(temp);
  return FALSE;
#endif
}
static void inbox(void) {
  WCHAR target[MAX_PATH];
  if (!rbFolder(target, L"\\Inbox") ||
      (INT_PTR)ShellExecuteW(NULL, L"open", target, NULL, NULL,
                             SW_SHOWNORMAL) <= 32)
    MessageBoxW(NULL, L"Cannot open My Documents\\RetroBridge\\Inbox.", TITLE,
                MB_ICONWARNING);
}
static LRESULT CALLBACK events(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == taskbar && taskbar)
    Shell_NotifyIconW(NIM_ADD, &tray);
  switch (msg) {
  case WM_APP + 23:
    return serverState == 2 && lastContact ? 0x524235 : 0;
  case WM_APP + 21:
    confirmSystem(w);
    return 0;
  case WM_APP + 20:
    showSystem();
    return 0;
  case WM_TIMER:
    check(w);
    return 0;
  case STATUS_MSG:
    linked = (lastContact && GetTickCount() - (DWORD)lastContact < 90000);
    lstrcpyW(tray.szTip, linked ? L"RetroBridge - Transfer connected"
                                : L"RetroBridge - Waiting for Linux");
    Shell_NotifyIconW(NIM_MODIFY, &tray);
    return 0;
  case CALLBACK_MSG:
    if (lp == WM_LBUTTONDBLCLK)
      showPanel(w);
    if (lp == WM_RBUTTONUP) {
      POINT p;
      GetCursorPos(&p);
      HMENU menu = CreatePopupMenu();
      AppendMenuW(menu, MF_GRAYED, 0,
                  linked ? L"Transfer connected" : L"Waiting for Linux");
      AppendMenuW(menu, MF_STRING, 4, L"Open RetroBridge");
      AppendMenuW(menu, MF_STRING, 5, L"System tools...");
      AppendMenuW(menu, MF_STRING, 1, L"Open inbox");
      AppendMenuW(menu, MF_STRING, 2, L"Check connection");
      AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
      AppendMenuW(menu, MF_STRING, 3, L"Exit RetroBridge");
      SetForegroundWindow(w);
      int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x,
                                  p.y, 0, w, NULL);
      DestroyMenu(menu);
      PostMessageW(w, WM_NULL, 0, 0);
      if (choice == 5)
        showSystem();
      if (choice == 4)
        showPanel(w);
      if (choice == 1)
        inbox();
      if (choice == 2)
        check(w);
      if (choice == 3)
        DestroyWindow(w);
    }
    return 0;
  case WM_DESTROY:
    closePanel();
    Shell_NotifyIconW(NIM_DELETE, &tray);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
static BOOL shortcut(LPCWSTR program, BOOL startup) {
  WCHAR desktop[MAX_PATH];
  if (FAILED(SHGetFolderPathW(NULL,
                              startup ? CSIDL_STARTUP : CSIDL_DESKTOPDIRECTORY,
                              NULL, 0, desktop)) ||
      !append(desktop, L"\\RetroBridge.lnk"))
    return FALSE;
  if (GetFileAttributesW(desktop) != INVALID_FILE_ATTRIBUTES)
    return FALSE;
  IShellLinkW *link = NULL;
  IPersistFile *file = NULL;
  BOOL ok = FALSE;
  if (FAILED(CoInitialize(NULL)))
    return FALSE;
  if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                 &IID_IShellLinkW, (void **)&link))) {
    if (SUCCEEDED(IShellLinkW_SetPath(link, program)) &&
        (!startup || SUCCEEDED(IShellLinkW_SetArguments(link, L"--startup"))) &&
        SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile,
                                             (void **)&file))) {
      ok = SUCCEEDED(IPersistFile_Save(file, desktop, TRUE));
      IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
  }
  CoUninitialize();
  return ok;
}
#include "setup.inc"
static int run(void) {
  int argc = 0;
  WCHAR **args = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!args)
    return 1;
#ifdef TEST_BUILD
  if (argc == 2 && !lstrcmpW(args[1], L"--preview")) {
    initPanel();
    showPanel(NULL);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
      if (!panelKeys(&msg)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
    return 0;
  }
#endif
  BOOL startup = argc == 2 && !lstrcmpW(args[1], L"--startup");
  BOOL enable = argc == 2 && !lstrcmpW(args[1], L"--enable-startup");
  BOOL maintenance = FALSE;
#ifdef TEST_BUILD
  maintenance = argc == 2 && (!lstrcmpW(args[1], L"--test-remove") ||
                              !lstrcmpW(args[1], L"--test-update"));
#endif
  if (argc > 1 && !startup && !enable && !maintenance) {
    int count = 0;
    for (int i = 1; i < argc; i++)
      if (sendFile(args[i]))
        count++;
#ifdef TEST_BUILD
    return count == argc - 1 ? 0 : 1;
#else
    if (count != argc - 1) {
      MessageBoxW(NULL,
                  L"Some files could not be copied. Check your connection, "
                  L"file names and free space. Existing files are kept. Send "
                  L"individual files, not folders.",
                  TITLE, MB_ICONWARNING);
      return 1;
    }
    MessageBoxW(NULL,
                L"Queued for Linux. See My Documents\\RetroBridge\\Sent after "
                L"delivery.",
                TITLE, MB_OK);
    return 0;
#endif
  }
  WCHAR self[MAX_PATH], local[MAX_PATH];
  DWORD length = GetModuleFileNameW(NULL, self, MAX_PATH);
  if (!length || length >= MAX_PATH ||
      FAILED(SHGetFolderPathW(NULL, CSIDL_SENDTO, NULL, 0, local)) ||
      !append(local, L"\\RetroBridge.exe"))
    return 1;
  if (enable) {
    if (lstrcmpiW(self, local) || !shortcut(local, TRUE)) {
      MessageBoxW(NULL,
                  L"Could not add the startup shortcut. Check the Startup "
                  L"folder for an existing entry.",
                  TITLE, MB_ICONWARNING);
      return 1;
    }
    return 0;
  }
  if (startup && lstrcmpiW(self, local))
    return 1;
  if (lstrcmpiW(self, local)) {
#ifndef TEST_BUILD
    BOOL installed = GetFileAttributesW(local) != INVALID_FILE_ATTRIBUTES;
    INT_PTR choice =
        DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(110), NULL,
                        setupDialog, installed);
    if (choice != IDOK)
      return choice == IDCANCEL ? 0 : 1;
    if (installed) {
      if (startAtLogin &&
          MessageBoxW(NULL,
                      L"Remove RetroBridge and its pairing from this account?",
                      TITLE, MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return 0;
      BOOL ok = maintain(self, local, startAtLogin);
      MessageBoxW(
          NULL,
          ok ? (startAtLogin
                    ? L"Removed. Check the firewall for any old exception."
                    : L"Updated. Open RetroBridge from your desktop.")
             : L"Maintenance failed. Exit RetroBridge first and check your "
               L"installation.",
          TITLE, ok ? MB_OK : MB_ICONWARNING);
      return ok ? 0 : 1;
    }
#else
    if (argc == 2 && !lstrcmpW(args[1], L"--test-remove"))
      return maintain(self, local, TRUE) ? 0 : 1;
    if (argc == 2 && !lstrcmpW(args[1], L"--test-update"))
      return maintain(self, local, FALSE) ? 0 : 1;
#endif
    if (GetFileAttributesW(local) != INVALID_FILE_ATTRIBUTES ||
        !rbImport(self, FALSE)) {
#ifndef TEST_BUILD
      MessageBoxW(NULL,
                  L"Setup stopped. Keep RetroBridge.pair beside the program. "
                  L"Existing installations and pairings are never overwritten.",
                  TITLE, MB_ICONWARNING);
#endif
      return 1;
    }
    if (!CopyFileW(self, local, TRUE)) {
      rbImport(self, TRUE);
      MessageBoxW(NULL,
                  L"Cannot install. If RetroBridge is already installed, open "
                  L"it from your desktop. No files were replaced.",
                  TITLE, MB_ICONWARNING);
      return 1;
    }
    BOOL made = shortcut(local, FALSE);
#ifdef TEST_BUILD
    return (made && signalHost()) ? 0 : 1;
#else
    if (startAtLogin && !shortcut(local, TRUE))
      MessageBoxW(NULL, L"Startup shortcut could not be created.", TITLE,
                  MB_ICONWARNING);
    if (!made)
      MessageBoxW(NULL,
                  L"Desktop shortcut unavailable. Open RetroBridge.exe in your "
                  L"SendTo folder instead.",
                  TITLE, MB_ICONWARNING);
    if ((INT_PTR)ShellExecuteW(NULL, L"open", local, NULL, NULL,
                               SW_SHOWNORMAL) > 32)
      return 0;
    MessageBoxW(NULL, L"Installed. Start RetroBridge from your desktop.", TITLE,
                MB_OK);
    return 1;
#endif
  }
  LocalFree(args);
  if (!rbLoad(NULL)) {
    MessageBoxW(
        NULL, L"Missing or invalid RetroBridge.pair in Local Application Data.",
        TITLE, MB_ICONWARNING);
    return 1;
  }
  HWND existing = FindWindowW(L"RetroBridgeXP1", NULL);
  if (existing) {
    if (!startup) {
      DWORD pid = 0;
      GetWindowThreadProcessId(existing, &pid);
      AllowSetForegroundWindow(pid);
      PostMessageW(existing, CALLBACK_MSG, 0, WM_LBUTTONDBLCLK);
    }
    return 0;
  }
  initPanel();
  WNDCLASSW cls = {0};
  cls.hInstance = GetModuleHandleW(NULL);
  cls.lpfnWndProc = events;
  cls.lpszClassName = L"RetroBridgeXP1";
  if (!RegisterClassW(&cls))
    return 1;
  HWND w = CreateWindowW(cls.lpszClassName, TITLE, 0, 0, 0, 0, 0, NULL, NULL,
                         cls.hInstance, NULL);
  if (!w)
    return 1;
  taskbar = RegisterWindowMessageW(L"TaskbarCreated");
  tray.cbSize = NOTIFYICONDATAW_V2_SIZE;
  tray.hWnd = w;
  tray.uID = 1;
  tray.uCallbackMessage = CALLBACK_MSG;
  tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
  tray.hIcon = LoadIconW(cls.hInstance, MAKEINTRESOURCEW(1));
  lstrcpyW(tray.szTip, L"RetroBridge - Checking transfer folder");
  if (!Shell_NotifyIconW(NIM_ADD, &tray)) {
    if (!startup)
      MessageBoxW(NULL, L"Could not add the tray icon.", TITLE, MB_ICONWARNING);
    return 1;
  }
  HANDLE server = CreateThread(NULL, 0, rbServer, w, 0, NULL);
  if (server)
    CloseHandle(server);
  check(w);
  SetTimer(w, 1, 30000, NULL);
  if (!startup)
    showPanel(w);
  MSG m;
  while (GetMessageW(&m, NULL, 0, 0) > 0) {
    if (panelKeys(&m))
      continue;
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  return 0;
}
void entry(void) { ExitProcess(run()); }
