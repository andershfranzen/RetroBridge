#define WINVER 0x0501
#define _WIN32_WINNT 0x0501
#define _WIN32_IE 0x0600
#define UNICODE
#define _UNICODE
#include <windows.h>

#include "link.h"
#include "system.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>

#define WIDTH 746
#define HEIGHT 492
#define FINISH (WM_APP + 10)
#define BLUE RGB(12, 61, 143)
#define INK RGB(28, 52, 84)
#define MUTED RGB(79, 98, 128)
#define WHITE RGB(255, 255, 255)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static HWND panel, table, nav[6], actions[4], box[3], statusLine;
static int page = 5, section;
static HFONT normal, bold, heading, logo, small;
static BOOL copying;
static WCHAR message[160];
static LPCWSTR sections[] = {L"Transfers",  L"Games",        L"Save backups",
                             L"Connection", L"System tools", L"My computer"};
static LPCWSTR descriptions[] = {
    L"Drag files here to send them to Linux, or use Send To in Explorer.",
    L"Launch an installed game on this computer.",
    L"Changed saves and profiles are copied to Linux every 30 minutes.",
    L"Only your paired Linux desktop can connect to this PC.",
    L"Open Windows utilities or inspect a live snapshot of this computer.",
    L"Current usage across this computer and its fixed disks."};
static LPCWSTR folders[] = {L"\\Inbox", L"\\Outbox", L"\\Sent"};
static LPCWSTR labels[] = {L"Inbox", L"Outbox", L"Sent"};
static LPCWSTR titles[] = {L"Battlefield 1942", L"Stronghold Crusader",
                           L"Warcraft III", L"Zoo Tycoon"};
static BOOL online(void) {
  return lastContact && GetTickCount() - (DWORD)lastContact < 50000;
}
static HFONT font(int size, int weight) {
  return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                     DEFAULT_QUALITY, DEFAULT_PITCH, L"Tahoma");
}
static void fill(HDC dc, RECT r, COLORREF color) {
  HBRUSH b = CreateSolidBrush(color);
  FillRect(dc, &r, b);
  DeleteObject(b);
}
static void text(HDC dc, HFONT f, COLORREF color, int x, int y, int width,
                 int h, LPCWSTR label) {
  HFONT old = SelectObject(dc, f);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, color);
  RECT r = {x, y, x + width, y + h};
  DrawTextW(dc, label, -1, &r,
            DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, old);
}
static void shade(HDC dc, int x, int y, int w, int h, COLORREF from,
                  COLORREF to) {
  TRIVERTEX v[2] = {{x, y, GetRValue(from) << 8, GetGValue(from) << 8,
                     GetBValue(from) << 8, 0},
                    {x + w, y + h, GetRValue(to) << 8, GetGValue(to) << 8,
                     GetBValue(to) << 8, 0}};
  GRADIENT_RECT g = {0, 1};
  GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_RECT_V);
}
#include "overview.inc"
static void paint(HWND w) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(w, &ps);
  fill(dc, (RECT){0, 0, WIDTH, HEIGHT}, WHITE);
  shade(dc, 0, 0, WIDTH, 78, RGB(49, 122, 221), RGB(19, 69, 166));
  fill(dc, (RECT){0, 77, WIDTH, 80}, RGB(136, 192, 87));
  DrawIconEx(dc, 19, 14, LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1)),
             48, 48, 0, NULL, DI_NORMAL);
  text(dc, logo, WHITE, 80, 10, 320, 34, L"RetroBridge");
  text(dc, normal, RGB(225, 239, 255), 82, 44, 365, 22, rbComputer);
  shade(dc, 0, 80, 177, HEIGHT - 111, RGB(223, 235, 255), RGB(172, 199, 244));
  fill(dc, (RECT){176, 80, 177, HEIGHT - 31}, RGB(137, 170, 221));
  text(dc, bold, BLUE, 17, 95, 148, 18, L"TASKS");
  text(dc, small, BLUE, 17, 378, 152, 20, L"PAIRED COMPUTER");
  text(dc, bold, INK, 17, 400, 153, 19, L"Linux");
  text(dc, normal, INK, 17, 420, 150, 18, rbPeer);
  text(dc, heading, BLUE, 199, 94, 500, 30, sections[page]);
  text(dc, normal, MUTED, 200, 126, 530, 22, descriptions[page]);
  if (page == 5)
    drawSpecs(dc);
  fill(dc, (RECT){0, 462, WIDTH, HEIGHT}, GetSysColor(COLOR_BTNFACE));
  fill(dc, (RECT){0, 461, WIDTH, 462}, RGB(166, 181, 206));
  EndPaint(w, &ps);
}
static void ownerDraw(DRAWITEMSTRUCT *d) {
  HDC dc = d->hDC;
  RECT r = d->rcItem;
  if (d->CtlID == 31) {
    drawMeters(dc);
    return;
  }
  if (d->CtlID == 30) {
    fill(dc, r, online() ? RGB(26, 104, 57) : RGB(35, 65, 123));
    fill(dc, (RECT){10, 10, 19, 19},
         online() ? RGB(160, 239, 117) : RGB(255, 210, 113));
    text(dc, bold, WHITE, 28, 0, r.right - 30, r.bottom,
         online() ? L"Connected" : L"Waiting for Linux");
    return;
  }
  int i = d->CtlID - 10;
  if (i < 0 || i > 5)
    return;
  BOOL active = (i == page);
  shade(dc, 0, 0, r.right, r.bottom, active ? RGB(57, 128, 222) : WHITE,
        active ? RGB(36, 85, 180) : RGB(228, 238, 255));
  fill(dc, (RECT){0, 0, 4, r.bottom},
       active ? RGB(135, 213, 68) : RGB(168, 195, 235));
  text(dc, bold, active ? WHITE : BLUE, 15, 0, 138, r.bottom, sections[i]);
  if (d->itemState & ODS_FOCUS) {
    InflateRect(&r, -3, -3);
    DrawFocusRect(dc, &r);
  }
}
static void status(LPCWSTR value) {
  lstrcpynW(message, value, COUNT(message));
  SetWindowTextW(statusLine, message);
}
static HWND control(LPCWSTR type, LPCWSTR label, DWORD style, int id, int x,
                    int y, int w, int h) {
  HWND item =
      CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                      panel, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(item, WM_SETFONT, (WPARAM)normal, FALSE);
  return item;
}
static void row(LPCWSTR name, LPCWSTR value, int id) {
  LVITEMW item = {0};
  item.mask = LVIF_TEXT | LVIF_PARAM;
  item.iItem = ListView_GetItemCount(table);
  item.pszText = (LPWSTR)name;
  item.lParam = id;
  int pos = ListView_InsertItem(table, &item);
  ListView_SetItemText(table, pos, 1, (LPWSTR)value);
}
static int selected(void) {
  LVITEMW item = {0};
  item.mask = LVIF_PARAM;
  item.iItem = ListView_GetNextItem(table, -1, LVNI_SELECTED);
  if (item.iItem < 0 || !ListView_GetItem(table, &item))
    return -1;
  return (int)item.lParam;
}
static BOOL savePath(int i, WCHAR *path) {
  if (i >= 4)
    return libraryPath(TRUE, i - 4, path);
  if (i < 0 || i > 3 ||
      FAILED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, path)) ||
      lstrlenW(path) + lstrlenW(saves[i]) + 2 > MAX_PATH)
    return FALSE;
  lstrcatW(path, L"\\");
  lstrcatW(path, saves[i]);
  return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}
static void backupLabel(WCHAR *s) {
  if (backupPending) {
    lstrcpyW(s, L"Requested");
    return;
  }
  if (!backupTime) {
    lstrcpyW(s, L"Waiting for Linux");
    return;
  }
  ULARGE_INTEGER stamp;
  stamp.QuadPart =
      ((ULONGLONG)(DWORD)backupTime + 11644473600ULL) * 10000000ULL;
  FILETIME utc = {stamp.LowPart, stamp.HighPart}, local;
  SYSTEMTIME t;
  FileTimeToLocalFileTime(&utc, &local);
  FileTimeToSystemTime(&local, &t);
  wsprintfW(s, L"%04u-%02u-%02u  %02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour,
            t.wMinute);
}
static void loadRows(void) {
  WCHAR path[MAX_PATH], value[96];
  int old = ListView_GetNextItem(table, -1, LVNI_SELECTED);
  SendMessageW(table, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(table);
  if (page == 0) {
    if (rbFolder(path, folders[section]) && lstrlenW(path) < MAX_PATH - 3) {
      lstrcatW(path, L"\\*");
      WIN32_FIND_DATAW data;
      HANDLE h = FindFirstFileW(path, &data);
      if (h != INVALID_HANDLE_VALUE) {
        do {
          if (data.dwFileAttributes &
                  (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) ||
              *data.cFileName == '.')
            continue;
          wsprintfW(value, L"%lu KB",
                    data.nFileSizeLow / 1024 + (data.nFileSizeLow % 1024 != 0));
          row(data.cFileName, value, 1);
        } while (FindNextFileW(h, &data));
        FindClose(h);
      }
    }
    if (!ListView_GetItemCount(table))
      row(section == 0   ? L"No files received yet"
          : section == 1 ? L"No files waiting"
                         : L"No files sent yet",
          L"", -1);
  } else if (page == 1) {
    for (int i = 0; i < 8; i++)
      if (gamePath(i, path))
        row(games[i], L"Installed", i);
    for (int i = 0; i < 4; i++) {
      wsprintfW(value, L"Game slot %d", i + 1);
      row(libraryPath(FALSE, i, path) ? path : L"Choose a game...", value,
          i + 8);
    }
  } else if (page == 2) {
    for (int i = 0; i < 4; i++)
      row(titles[i], savePath(i, path) ? L"Monitored" : L"Folder unavailable",
          i);
    for (int i = 0; i < 4; i++) {
      wsprintfW(value, L"Save slot %d", i + 1);
      row(libraryPath(TRUE, i, path) ? path : L"Choose a save folder...", value,
          i + 4);
    }
    backupLabel(value);
    row(L"Last backup check", value, -1);
  } else {
    row(L"Paired Linux desktop", rbPeer, 0);
    row(rbComputer, rbLocal, 1);
    row(L"Secure connection", online() ? L"Connected" : L"Waiting", 2);
    row(L"Local listener",
        serverState == 2  ? L"TCP 42672"
        : serverState < 0 ? L"Check pairing key"
                          : L"Waiting for network",
        3);
    row(L"Transport", L"TLS 1.2 / AES-GCM", 4);
    row(L"Remote Desktop",
        GetSystemMetrics(SM_REMOTESESSION) ? L"Active" : L"Console", 5);
    row(L"RetroBridge", L"2.0.0   (x86)", 6);
  }
  if (old >= 0 && old < ListView_GetItemCount(table))
    ListView_SetItemState(table, old, LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
  SendMessageW(table, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(table, NULL, TRUE);
}
static void switchPage(int p) {
  page = p;
  for (unsigned i = 0; i < COUNT(nav); i++)
    InvalidateRect(nav[i], NULL, TRUE);
  KillTimer(panel, 2);
  if (p == 5) {
    specs();
    sampleMeters(FALSE);
    if (IsWindowVisible(panel) && !IsIconic(panel))
      SetTimer(panel, 2, 1000, NULL);
  }
  ShowWindow(meters, p == 5 ? SW_SHOW : SW_HIDE);
  ShowWindow(table, p >= 4 ? SW_HIDE : SW_SHOW);
  systemPage(panel, p == 4);
  if (p >= 4) {
    for (unsigned i = 0; i < COUNT(actions); i++)
      ShowWindow(actions[i], SW_HIDE);
    for (unsigned i = 0; i < COUNT(box); i++)
      ShowWindow(box[i], SW_HIDE);
    InvalidateRect(panel, NULL, TRUE);
    if (p == 5)
      status(L"Graphs show 60 samples. Disk usage updates every 30 "
             L"seconds. Press F5 to refresh.");
    else
      status(L"F5 refreshes this view. The paired computer can request live "
             L"reports while this window is closed.");
    return;
  }
  LPCWSTR buttons[][4] = {
      {L"Send file...", L"Open folder", L"Refresh", NULL},
      {L"Play game", L"Refresh", L"Choose game", L"Clear slot"},
      {L"Back up now", L"Open saves", L"Choose folder", L"Clear slot"},
      {L"Refresh", L"RDP folder", L"Minimize to tray", NULL}};
  LPCWSTR headers[] = {L"File name", L"Game", L"Save location", L"Details"};
  for (int i = 0; i < 4; i++) {

    if (buttons[p][i])
      SetWindowTextW(actions[i], buttons[p][i]);
    ShowWindow(actions[i], buttons[p][i] ? SW_SHOW : SW_HIDE);
  }
  for (int i = 0; i < 3; i++) {
    ShowWindow(box[i], p == 0 ? SW_SHOW : SW_HIDE);
    SendMessageW(box[i], BM_SETCHECK,
                 i == section ? BST_CHECKED : BST_UNCHECKED, 0);
  }
  MoveWindow(table, 200, p ? 162 : 199, 524, p ? 232 : 195, TRUE);
  LVCOLUMNW col = {0};
  col.mask = LVCF_TEXT;
  col.pszText = (LPWSTR)headers[p];
  ListView_SetColumn(table, 0, &col);
  col.pszText = p == 0 ? L"Size" : p == 3 ? L"Value" : L"Status";
  ListView_SetColumn(table, 1, &col);
  loadRows();
  InvalidateRect(panel, NULL, TRUE);
  status(p == 0   ? L"Files stay on this PC until Linux confirms delivery."
         : p == 1 ? L"Select a game and click Play game."
         : p == 2 ? L"Backups are stored on your Linux desktop."
                  : L"Closing the window keeps the connector in the "
                    L"notification area.");
}
static void openDir(LPCWSTR path) {
  if ((INT_PTR)ShellExecuteW(panel, L"open", path, NULL, NULL, SW_SHOWNORMAL) <=
      32)
    status(L"Cannot open this location. Check your connection.");
}
typedef struct {
  DWORD count;
  WCHAR paths[1][MAX_PATH];
} Job;
static DWORD WINAPI copyJob(LPVOID raw) {
  Job *job = raw;
  DWORD failed = 0;
  for (DWORD i = 0; i < job->count; i++)
    if (!sendFile(job->paths[i]))
      failed++;
  HeapFree(GetProcessHeap(), 0, job);
  PostMessageW(panel, FINISH, failed, 0);
  return 0;
}
static void queue(HDROP drop) {
  if (copying) {
    status(L"Wait for the current copy to finish.");
    return;
  }
  DWORD count = drop ? DragQueryFileW(drop, 0xffffffff, NULL, 0) : 1;
  if (!count || count > 256) {
    status(L"Choose up to 256 individual files.");
    return;
  }
  Job *job = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                       sizeof(Job) + (count - 1) * MAX_PATH * sizeof(WCHAR));
  if (!job)
    return;
  job->count = count;
  if (drop) {
    for (DWORD i = 0; i < count; i++)
      if (DragQueryFileW(drop, i, NULL, 0) < MAX_PATH)
        DragQueryFileW(drop, i, job->paths[i], MAX_PATH);
  } else {
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = panel;
    dialog.lpstrFilter = L"All files\0*.*\0";
    dialog.lpstrFile = job->paths[0];
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrTitle = L"Send to Linux";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
      HeapFree(GetProcessHeap(), 0, job);
      return;
    }
  }
  HANDLE t = CreateThread(NULL, 0, copyJob, job, 0, NULL);
  if (t) {
    CloseHandle(t);
    copying = TRUE;
    status(L"Copying files to the outbox...");
  } else {
    HeapFree(GetProcessHeap(), 0, job);
    status(L"Could not start the copy.");
  }
}
static void action(int n) {
  WCHAR path[MAX_PATH];
  int id = selected();
  if (page == 0 && n == 0) {
    queue(NULL);
    return;
  }
  if (page == 0 && n == 1) {
    if (rbFolder(path, folders[section]))
      openDir(path);
    return;
  }
  if ((page == 1 || page == 2) && n >= 2) {
    BOOL save = page == 2;
    int slot = id - (save ? 4 : 8);
    if (slot < 0 || slot > 3) {
      status(L"Select one of the four custom slots first.");
      return;
    }
    path[0] = 0;
    if (n == 2 && save) {
      BROWSEINFOW b = {0};
      b.hwndOwner = panel;
      b.lpszTitle = L"Choose a game save folder on a local disk";
      b.ulFlags = BIF_RETURNONLYFSDIRS;
      LPITEMIDLIST item = SHBrowseForFolderW(&b);
      if (!item)
        return;
      BOOL ok = SHGetPathFromIDListW(item, path);
      CoTaskMemFree(item);
      if (!ok)
        return;
    } else if (n == 2) {
      OPENFILENAMEW dialog = {0};
      dialog.lStructSize = sizeof(dialog);
      dialog.hwndOwner = panel;
      dialog.lpstrFilter = L"Game executable\0*.exe\0";
      dialog.lpstrFile = path;
      dialog.nMaxFile = MAX_PATH;
      dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
      if (!GetOpenFileNameW(&dialog))
        return;
    }
    WCHAR prompt[512];
    wsprintfW(prompt, L"%s\n\n%s",
              n == 3 ? L"Clear this slot? Files will stay on disk."
              : save ? L"Allow Linux to copy all files in this folder and its "
                       L"subfolders?"
                     : L"Allow your paired computer to launch this game?",
              path);
    if (MessageBoxW(panel, prompt, L"RetroBridge library",
                    MB_YESNO | MB_DEFBUTTON2) != IDYES)
      return;
    if (!librarySet(save, slot, n == 3 ? NULL : path)) {
      status(L"Choose a valid local game or save folder.");
      return;
    }
    loadRows();
    status(L"Library updated.");
    return;
  }
  if (page == 1 && n == 0) {
    if (id < 0 || !gamePath(id, path)) {
      status(L"Select an installed game first.");
      return;
    }
    openDir(path);
    return;
  }
  if (page == 2 && n == 0) {
    InterlockedExchange(&backupPending, 1);
    loadRows();
    status(L"Backup requested. Linux will pick it up on the next connection.");
    return;
  }
  if (page == 2 && n == 1) {
    if (savePath(id, path))
      openDir(path);
    else
      status(L"Select a monitored folder first.");
    return;
  }
  if (page == 3 && n == 1) {
    if (GetSystemMetrics(SM_REMOTESESSION))
      openDir(L"\\\\tsclient\\Transfe");
    else
      status(L"The redirected folder requires Remote Desktop.");
    return;
  }
  if (page == 3 && n == 2) {
    ShowWindow(panel, SW_HIDE);
    return;
  }
  loadRows();
  status(L"Refreshed.");
}
static LRESULT CALLBACK panelProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_PAINT:
    paint(w);
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_DRAWITEM:
    ownerDraw((DRAWITEMSTRUCT *)lp);
    return TRUE;
  case WM_COMMAND: {
    int id = LOWORD(wp);
    if (id >= 10 && id < 16)
      switchPage(id - 10);
    if (id >= 40 && id < 43) {
      section = id - 40;
      switchPage(0);
    }
    if (id >= 50 && id < 54)
      action(id - 50);
    return 0;
  }
  case WM_NOTIFY:
    if (((NMHDR *)lp)->hwndFrom == table && ((NMHDR *)lp)->code == NM_DBLCLK)
      action(page == 0 || page == 2 ? 1 : 0);
    break;
  case WM_DROPFILES:
    queue((HDROP)wp);
    DragFinish((HDROP)wp);
    return 0;
  case FINISH:
    copying = FALSE;
    section = 1;
    switchPage(0);
    status(
        wp ? L"Some files were skipped. Check for duplicate names or folders."
           : L"Queued for Linux. Delivered files move to Sent.");
    return 0;
  case WM_SIZE:
  case WM_SHOWWINDOW: {
    BOOL active = msg == WM_SHOWWINDOW
                      ? (BOOL)wp
                      : wp != SIZE_MINIMIZED && IsWindowVisible(w);
    KillTimer(w, 1);
    KillTimer(w, 2);
    if (active) {
      SetTimer(w, 1, 3000, NULL);
      if (page == 5 && meters)
        SetTimer(w, 2, 1000, NULL);
    }
    break;
  }
  case WM_TIMER:
    if (!IsWindowVisible(w) || IsIconic(w))
      return 0;
    if (wp == 2) {
      if (page == 5)
        sampleMeters(FALSE);
      return 0;
    }
    InvalidateRect(GetDlgItem(w, 30), NULL, FALSE);
    if (page == 0 || page == 2 || page == 3)
      loadRows();
    return 0;
  case WM_CLOSE:
#ifdef TEST_BUILD
    PostQuitMessage(0);
#else
    ShowWindow(w, SW_HIDE);
#endif
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
void initPanel(void) {
  INITCOMMONCONTROLSEX init = {sizeof(init),
                               ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&init);
  WNDCLASSW c = {0};
  c.hInstance = GetModuleHandleW(NULL);
  c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
  c.hCursor = LoadCursorW(NULL, IDC_ARROW);
  c.lpszClassName = L"RetroBridgePanel";
  c.lpfnWndProc = panelProc;
  RegisterClassW(&c);
}
void showPanel(HWND owner) {
  (void)owner;
  if (!panel) {
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX |
                  WS_CLIPCHILDREN;
    RECT r = {0, 0, WIDTH, HEIGHT};
    AdjustWindowRect(&r, style, FALSE);
    int width = r.right - r.left, height = r.bottom - r.top;
    panel = CreateWindowW(L"RetroBridgePanel", L"RetroBridge  -  Windows XP",
                          style, (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
                          (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width,
                          height, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!panel)
      return;
    normal = font(13, FW_NORMAL);
    bold = font(13, FW_BOLD);
    heading = font(21, FW_BOLD);
    logo = font(27, FW_BOLD);
    small = font(11, FW_BOLD);
    for (int i = 0; i < 6; i++) {
      nav[i] = control(L"BUTTON", sections[i], WS_TABSTOP | BS_OWNERDRAW,
                       10 + i, 12, 120 + 41 * ((i + 1) % 6), 152, 35);
      if (i < 4)
        actions[i] = control(L"BUTTON", L"", WS_TABSTOP, 50 + i, 200 + i * 136,
                             410, 124, 32);
    }
    meters = control(L"STATIC", L"", SS_OWNERDRAW, 31, 200, 155, 524, 82);
    control(L"STATIC", L"", SS_OWNERDRAW, 30, 569, 24, 155, 30);
    for (int i = 0; i < 3; i++)
      box[i] = control(L"BUTTON", labels[i],
                       BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_TABSTOP |
                           (i ? 0 : WS_GROUP),
                       40 + i, 200 + 104 * i, 160, 103, 29);
    statusLine = control(L"STATIC", L"",
                         SS_CENTERIMAGE | SS_LEFTNOWORDWRAP | SS_NOPREFIX, 80,
                         12, 462, WIDTH - 24, 30);
    table = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                                LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                            200, 199, 524, 195, panel, (HMENU)60,
                            GetModuleHandleW(NULL), NULL);
    SendMessageW(table, WM_SETFONT, (WPARAM)normal, TRUE);
    ListView_SetExtendedListViewStyle(
        table, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    LVCOLUMNW col = {0};
    col.mask = LVCF_WIDTH | LVCF_TEXT;
    col.cx = 327;
    col.pszText = L"File name";
    ListView_InsertColumn(table, 0, &col);
    col.cx = 171;
    col.pszText = L"Size";
    ListView_InsertColumn(table, 1, &col);
    DragAcceptFiles(panel, TRUE);
  }
  switchPage(page);
  ShowWindow(panel, SW_RESTORE);
  SetForegroundWindow(panel);
}
void showSystem(void) {
  page = 4;
  showPanel(NULL);
}
BOOL panelKeys(MSG *msg) {
  if (!panel || !IsWindowVisible(panel))
    return FALSE;
  if (msg->message == WM_KEYDOWN) {
    if (msg->wParam == VK_F7) {
      switchPage(5);
      return TRUE;
    }
    if (msg->wParam == VK_F6) {
      switchPage(4);
      return TRUE;
    }
    if (msg->wParam >= VK_F1 && msg->wParam <= VK_F4) {
      switchPage(msg->wParam - VK_F1);
      return TRUE;
    }
    if (msg->wParam == VK_F5) {
      if (page == 5) {
        gotSpecs = FALSE;
        specs();
        sampleMeters(TRUE);
        InvalidateRect(panel, NULL, TRUE);
      } else if (page == 4)
        systemPage(panel, TRUE);
      else
        loadRows();
      return TRUE;
    }
    if (msg->wParam == VK_ESCAPE) {
      SendMessageW(panel, WM_CLOSE, 0, 0);
      return TRUE;
    }
    if (msg->wParam == VK_RETURN && GetFocus() == table) {
      action(page == 0 || page == 2 ? 1 : 0);
      return TRUE;
    }
  }
  return IsDialogMessageW(panel, msg);
}
void closePanel(void) {
  if (panel)
    DestroyWindow(panel);
}
