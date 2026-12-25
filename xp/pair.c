#define WINVER 0x0501
#define _WIN32_WINNT 0x0501
#define UNICODE
#define _UNICODE
#include "link.h"
#include <shlobj.h>
#include <windows.h>

WCHAR rbLocal[16], rbPeer[16], rbComputer[MAX_COMPUTERNAME_LENGTH + 1];
DWORD rbAddress, rbSource;

static BOOL lan(BYTE *ip) {
  return ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
         (ip[0] == 192 && ip[1] == 168);
}
static BOOL profilePath(WCHAR *path) {
  if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, path)) ||
      lstrlenW(path) + 19 >= MAX_PATH)
    return FALSE;
  lstrcatW(path, L"\\RetroBridge.pair");
  return TRUE;
}
static BOOL parsePair(LPCWSTR path, BYTE *key) {
  BYTE b[44] = {0};
  HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                         OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return FALSE;
  DWORD n;
  BOOL ok = GetFileSize(h, NULL) == sizeof(b) &&
            ReadFile(h, b, sizeof(b), &n, NULL) && n == sizeof(b);
  CloseHandle(h);
  ok = ok && b[0] == 'R' && b[1] == 'B' && b[2] == '0' && b[3] == '3' &&
       lan(b + 4) && lan(b + 8);
  if (ok) {
    CopyMemory(&rbAddress, b + 4, 4);
    CopyMemory(&rbSource, b + 8, 4);
    ok = rbSource != rbAddress;
    wsprintfW(rbLocal, L"%u.%u.%u.%u", b[4], b[5], b[6], b[7]);
    wsprintfW(rbPeer, L"%u.%u.%u.%u", b[8], b[9], b[10], b[11]);
    if (key)
      CopyMemory(key, b + 12, 32);
  }
  SecureZeroMemory(b, sizeof(b));
  return ok;
}
BOOL rbLoad(BYTE *key) {
  DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
  GetComputerNameW(rbComputer, &size);
  WCHAR path[MAX_PATH];
  return profilePath(path) && parsePair(path, key);
}
BOOL rbImport(LPCWSTR exe, BOOL rollback) {
  WCHAR src[MAX_PATH], dest[MAX_PATH];
  if (!profilePath(dest))
    return FALSE;
  if (rollback)
    return DeleteFileW(dest);
  lstrcpyW(src, exe);
  int i = lstrlenW(src);
  while (i && src[i - 1] != L'\\')
    --i;
  if (!i || i + 17 >= MAX_PATH)
    return FALSE;
  lstrcpyW(src + i, L"RetroBridge.pair");
  if (!parsePair(src, NULL))
    return FALSE;
#ifndef TEST_BUILD
  WCHAR msg[512];
  wsprintfW(msg,
            L"Pair this PC (%s) with Linux at %s?\n\nOnly continue if you "
            L"created these files on that Linux PC. The paired computer can "
            L"transfer files, back up supported saves, launch supported games "
            L"and request shutdown or restart.",
            rbLocal, rbPeer);
  if (MessageBoxW(NULL, msg, L"RetroBridge pairing",
                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
    return FALSE;
#endif
  return CopyFileW(src, dest, TRUE);
}
