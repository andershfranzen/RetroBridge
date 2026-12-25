#ifndef TEST_BUILD
static BOOL startAtLogin;
static INT_PTR CALLBACK setupDialog(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_INITDIALOG) {
    if (lp) {
      SetDlgItemTextW(w, 121, L"Maintain your RetroBridge installation");
      SetDlgItemTextW(
          w, 122,
          L"Exit the tray app first. Update keeps pairing and shortcuts. "
          L"Remove deletes the installed program, pairing and matching "
          L"shortcuts. Your transfers stay on disk.");
      SetDlgItemTextW(w, 1, L"Update");
      SetDlgItemTextW(w, 123, L"Remove RetroBridge instead");
    }
    return TRUE;
  }
  if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
    startAtLogin = IsDlgButtonChecked(w, 123) == BST_CHECKED;
    EndDialog(w, LOWORD(wp));
    return TRUE;
  }
  return FALSE;
}
#endif
static void removeShortcut(LPCWSTR local, int folder) {
  WCHAR path[MAX_PATH], target[MAX_PATH];
  if (FAILED(SHGetFolderPathW(NULL, folder, NULL, 0, path)) ||
      !append(path, L"\\RetroBridge.lnk") || FAILED(CoInitialize(NULL)))
    return;
  IShellLinkW *link;
  IPersistFile *file;
  if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                 &IID_IShellLinkW, (void **)&link))) {
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile,
                                             (void **)&file))) {
      if (SUCCEEDED(IPersistFile_Load(file, path, STGM_READ)) &&
          IShellLinkW_GetPath(link, target, MAX_PATH, NULL, SLGP_RAWPATH) ==
              S_OK &&
          !lstrcmpiW(target, local))
        DeleteFileW(path);
      IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
  }
  CoUninitialize();
}
// Read version data only. Never run a file merely because it has this name.
static BOOL isCompanion(LPCWSTR path) {
  DWORD a = GetFileAttributesW(path);
  if (a == INVALID_FILE_ATTRIBUTES ||
      (a & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
    return FALSE;
  HMODULE h = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE);
  if (!h)
    return FALSE;
  HRSRC res = FindResourceW(h, MAKEINTRESOURCEW(1), RT_VERSION);
  HGLOBAL data = res ? LoadResource(h, res) : NULL;
  LPCWSTR ptr = data ? LockResource(data) : NULL;
  DWORD size = res ? SizeofResource(h, res) : 0;
  BOOL ok = FALSE;
  const WCHAR product[] = L"RetroBridge for Windows XP";
  for (DWORD i = 0; ptr && i * 2 + sizeof(product) <= size; i++)
    if (!memcmp(ptr + i, product, sizeof(product))) {
      ok = TRUE;
      break;
    }
  FreeLibrary(h);
  return ok;
}
static BOOL maintain(LPCWSTR self, LPCWSTR local, BOOL remove) {
  if (FindWindowW(L"RetroBridgeXP1", NULL) || !rbLoad(NULL) ||
      !isCompanion(local))
    return FALSE;
  WCHAR next[MAX_PATH], old[MAX_PATH];
  lstrcpyW(next, local);
  lstrcpyW(old, local);
  if (!append(next, L".new") || !append(old, L".previous"))
    return FALSE;
  if (GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES && !isCompanion(old))
    return FALSE;
  if (remove) {
    if (isCompanion(old) && !DeleteFileW(old))
      return FALSE;
    if (!DeleteFileW(local))
      return FALSE;
    removeShortcut(local, CSIDL_STARTUP);
    removeShortcut(local, CSIDL_DESKTOPDIRECTORY);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\RetroBridge\\Library");
    return rbImport(self, TRUE);
  }
  if (!CopyFileW(self, next, TRUE))
    return FALSE;
  if (!ReplaceFileW(local, next, old, 0, NULL, NULL)) {
    DeleteFileW(next);
    if (GetFileAttributesW(local) == INVALID_FILE_ATTRIBUTES)
      MoveFileW(old, local);
    return FALSE;
  }
  return TRUE;
}
