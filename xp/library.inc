// Only the local XP picker can change these four game and four save slots.
#define LIBRARY L"Software\\RetroBridge\\Library"
static BOOL validLibraryPath(WCHAR *path, BOOL save) {
  if (lstrlenW(path) < 4 || path[1] != L':' || path[2] != L'\\')
    return FALSE;
  WCHAR root[] = L"C:\\";
  root[0] = path[0];
  if (GetDriveTypeW(root) != DRIVE_FIXED)
    return FALSE;
  for (WCHAR *p = path + 3; *p; p++) {
    if (*p == L':')
      return FALSE;
    if (*p == L'\\') {
      *p = 0;
      BOOL ok = directory(path);
      *p = L'\\';
      if (!ok)
        return FALSE;
    }
  }
  if (save)
    return directory(path);
  DWORD attr = GetFileAttributesW(path);
  return attr != INVALID_FILE_ATTRIBUTES &&
         !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
         !lstrcmpiW(path + lstrlenW(path) - 4, L".exe");
}
BOOL libraryPath(BOOL save, int i, WCHAR *path) {
  if (i < 0 || i >= 4)
    return FALSE;
  WCHAR key[16];
  wsprintfW(key, L"%s%d", save ? L"Save" : L"Game", i);
  HKEY h;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, LIBRARY, 0, KEY_QUERY_VALUE, &h))
    return FALSE;
  DWORD type, n = MAX_PATH * sizeof(WCHAR);
  BOOL ok = !RegQueryValueExW(h, key, NULL, &type, (BYTE *)path, &n) &&
            type == REG_SZ && n >= 2 && n % 2 == 0 && !path[n / 2 - 1];
  RegCloseKey(h);
  return ok && validLibraryPath(path, save);
}
BOOL librarySet(BOOL save, int i, WCHAR *path) {
  if (i < 0 || i >= 4 || (path && !validLibraryPath(path, save)))
    return FALSE;
  WCHAR key[16];
  wsprintfW(key, L"%s%d", save ? L"Save" : L"Game", i);
  HKEY h;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, LIBRARY, 0, NULL, 0, KEY_SET_VALUE,
                      NULL, &h, NULL))
    return FALSE;
  LONG result = path ? RegSetValueExW(h, key, 0, REG_SZ, (BYTE *)path,
                                      2 * (lstrlenW(path) + 1))
                     : RegDeleteValueW(h, key);
  RegCloseKey(h);
  return result == ERROR_SUCCESS;
}
