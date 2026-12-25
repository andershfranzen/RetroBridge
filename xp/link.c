#define WINVER 0x0501
#define _WIN32_WINNT 0x0501
#define UNICODE
#define _UNICODE
#include <winsock2.h>

#include "link.h"
#include "system.h"
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <windows.h>

#define PORT 42672
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
LPCWSTR games[] = {L"Battlefield 1942",
                   L"Battlefield 1942 - Secret Weapons of WWII",
                   L"Battlefield 1942 - The Road to Rome",
                   L"Stronghold Crusader",
                   L"Stronghold Crusader Extreme",
                   L"Warcraft III - Reign of Chaos",
                   L"Warcraft III - The Frozen Throne",
                   L"Zoo Tycoon"};
LPCWSTR saves[] = {L"Battlefield 1942\\Mods\\bf1942\\Settings\\Profiles",
                   L"Stronghold Crusader\\saves",
                   L"Warcraft III - Complete Edition\\save",
                   L"Zoo Tycoon\\Saved Games"};
volatile LONG lastContact, backupPending, backupTime, serverState;
static BOOL add(WCHAR *p, LPCWSTR s) {
  if (lstrlenW(p) + lstrlenW(s) >= MAX_PATH)
    return FALSE;
  lstrcatW(p, s);
  return TRUE;
}
static BOOL directory(LPCWSTR path) {
  DWORD a = GetFileAttributesW(path);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) &&
         !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}
BOOL rbFolder(WCHAR *p, LPCWSTR leaf) {
  if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, p)) ||
      !add(p, L"\\RetroBridge"))
    return FALSE;
  CreateDirectoryW(p, NULL);
  if (!directory(p) || !add(p, leaf))
    return FALSE;
  CreateDirectoryW(p, NULL);
  return directory(p);
}
static int randomBytes(void *ctx, unsigned char *p, size_t n) {
  return CryptGenRandom((HCRYPTPROV)ctx, n, p) ? 0 : -1;
}
static int transmit(void *ctx, const unsigned char *p, size_t n) {
  return send(*(SOCKET *)ctx, (const char *)p, n, 0);
}
static int receive(void *ctx, unsigned char *p, size_t n) {
  return recv(*(SOCKET *)ctx, (char *)p, n, 0);
}
typedef mbedtls_ssl_context Channel;
static BOOL io(Channel *c, void *buf, DWORD n, BOOL write) {
  unsigned char *p = buf;
  while (n) {
    int amount = write ? mbedtls_ssl_write(c, p, n) : mbedtls_ssl_read(c, p, n);
    if (amount <= 0)
      return FALSE;
    p += amount;
    n -= amount;
  }
  return TRUE;
}
static BOOL number(Channel *c, DWORD v) {
  v = htonl(v);
  return io(c, &v, 4, TRUE);
}
static BOOL readnum(Channel *c, DWORD *v) {
  if (!io(c, v, 4, FALSE))
    return FALSE;
  *v = ntohl(*v);
  return TRUE;
}
#include "library.inc"
BOOL gamePath(DWORD id, WCHAR *path) {
  if (id >= 8)
    return id < 12 && libraryPath(FALSE, id - 8, path);
  return id < COUNT(games) &&
         SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL,
                                    0, path)) &&
         add(path, L"\\") && add(path, games[id]) && add(path, L".lnk") &&
         GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}
static DWORD gamesMask(void) {
  WCHAR path[MAX_PATH];
  DWORD mask = 0;
  for (unsigned i = 0; i < 12; i++)
    if (gamePath(i, path))
      mask |= 1u << i;
  return mask;
}
static unsigned char chunk[16384];
static BOOL stream(Channel *c, HANDLE f, DWORD size, BOOL upload) {
  while (size) {
    DWORD n = size > sizeof(chunk) ? sizeof(chunk) : size, done = 0;
    if (upload) {
      if (!io(c, chunk, n, FALSE) || !WriteFile(f, chunk, n, &done, NULL) ||
          done != n)
        return FALSE;
    } else if (!ReadFile(f, chunk, n, &done, NULL) || done != n ||
               !io(c, chunk, n, TRUE))
      return FALSE;
    size -= n;
  }
  return TRUE;
}
static BOOL safeName(WCHAR *name) {
  if (!*name || *name == '.' || name[lstrlenW(name) - 1] == '.' ||
      name[lstrlenW(name) - 1] == ' ')
    return FALSE;
  WCHAR head[9] = {0};
  int j = 0;
  for (int i = 0; name[i]; i++) {
    if (name[i] < 32 || wcschr(L"\\/:*?\"<>|", name[i]))
      return FALSE;
    if (j >= 0 && j < 8) {
      if (name[i] == '.' || name[i] == ' ')
        j = -1;
      else
        head[j++] = name[i];
    }
  }
  CharUpperBuffW(head, lstrlenW(head));
  if (!lstrcmpW(head, L"NUL") || !lstrcmpW(head, L"CON") ||
      !lstrcmpW(head, L"PRN") || !lstrcmpW(head, L"AUX"))
    return FALSE;
  if (lstrlenW(head) == 4) {
    head[3] = 0;
    if (!lstrcmpW(head, L"COM") || !lstrcmpW(head, L"LPT"))
      return FALSE;
  }
  return TRUE;
}
#include "transfer.inc"
static void put(Channel *c, BOOL verified) {
  WCHAR folder[MAX_PATH], dest[MAX_PATH], tmp[MAX_PATH], name[MAX_PATH];
  DWORD n, size;
  if (!readnum(c, &n) || !n || n > 180 || !io(c, name, 2 * n, FALSE) ||
      !readnum(c, &size))
    return;
  name[n] = 0;
  if ((DWORD)lstrlenW(name) != n || !safeName(name) ||
      !rbFolder(folder, L"\\Inbox")) {
    number(c, 2);
    return;
  }
  lstrcpyW(dest, folder);
  if (!add(dest, L"\\") || !add(dest, name)) {
    number(c, 2);
    return;
  }
  if (GetFileAttributesW(dest) != INVALID_FILE_ATTRIBUTES) {
    number(c, 3);
    return;
  }
  if (verified) {
    if (!partialPath(tmp, name)) {
      number(c, 2);
      return;
    }
    HANDLE f = CreateFileW(tmp, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (f == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(f, &info) ||
        info.nNumberOfLinks != 1 || info.nFileSizeHigh ||
        (info.dwFileAttributes &
         (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
      if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
      number(c, 2);
      return;
    }
    BOOL ok = number(c, 0) && blocks(c, f, size, TRUE) && FlushFileBuffers(f);
    DWORD commit;
    ok = ok && readnum(c, &commit) && commit == 1;
    CloseHandle(f);
    number(c, ok && MoveFileExW(tmp, dest, MOVEFILE_WRITE_THROUGH) ? 0 : 2);
    return;
  }
  if (!GetTempFileNameW(folder, L"rbt", 0, tmp)) {
    number(c, 2);
    return;
  }
  HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, NULL);
  BOOL ok = f != INVALID_HANDLE_VALUE && number(c, 0) &&
            stream(c, f, size, TRUE) && FlushFileBuffers(f);
  if (f != INVALID_HANDLE_VALUE)
    CloseHandle(f);
  if (ok)
    ok = MoveFileW(tmp, dest);
  if (!ok)
    DeleteFileW(tmp);
  number(c, ok ? 0 : 2);
}
static BOOL walk(Channel *c, LPCWSTR base, LPCWSTR prefix, BOOL queue,
                 int depth, BOOL verified) {
  if (depth > 12)
    return FALSE;
  WCHAR path[MAX_PATH], rel[MAX_PATH];
  WIN32_FIND_DATAW data;
  lstrcpyW(path, base);
  if (!add(path, L"\\*"))
    return FALSE;
  HANDLE it = FindFirstFileW(path, &data);
  if (it == INVALID_HANDLE_VALUE)
    return GetLastError() == ERROR_FILE_NOT_FOUND;
  BOOL ok = TRUE;
  do {
    if (*data.cFileName == '.' ||
        !lstrcmpiW(data.cFileName, L"RetroBridge.pair") ||
        !lstrcmpiW(data.cFileName, L"RetroBridge.key") ||
        (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
      continue;
    lstrcpyW(path, base);
    lstrcpyW(rel, prefix);
    if (!add(path, L"\\") || !add(path, data.cFileName) ||
        !add(rel, data.cFileName)) {
      ok = FALSE;
      break;
    }
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (!queue && (!add(rel, L"/") ||
                     !walk(c, path, rel, FALSE, depth + 1, verified))) {
        ok = FALSE;
        break;
      }
      continue;
    }
    if (data.nFileSizeHigh || data.nFileSizeLow == 0xffffffff) {
      ok = FALSE;
      break;
    }
    DWORD n = lstrlenW(rel), answer;
    ok = number(c, n) && io(c, rel, n * 2, TRUE) &&
         number(c, data.nFileSizeLow) &&
         number(c, data.ftLastWriteTime.dwHighDateTime) &&
         number(c, data.ftLastWriteTime.dwLowDateTime) && readnum(c, &answer);
    if (!ok)
      break;
    if (!answer)
      continue;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (f == INVALID_HANDLE_VALUE) {
      ok = FALSE;
      break;
    }
    BY_HANDLE_FILE_INFORMATION info;
    ok = GetFileInformationByHandle(f, &info) &&
         !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
         !info.nFileSizeHigh && info.nFileSizeLow == data.nFileSizeLow &&
         CompareFileTime(&info.ftLastWriteTime, &data.ftLastWriteTime) == 0 &&
         (verified ? blocks(c, f, data.nFileSizeLow, FALSE)
                   : stream(c, f, data.nFileSizeLow, FALSE));
    CloseHandle(f);
    if (!ok || !readnum(c, &answer) || answer != 1) {
      ok = FALSE;
      break;
    }
    if (queue) {
      WCHAR sent[MAX_PATH];
      if (!rbFolder(sent, L"\\Sent") || !add(sent, L"\\") ||
          !add(sent, data.cFileName) || !MoveFileW(path, sent)) {
        ok = FALSE;
        break;
      }
    }
  } while (FindNextFileW(it, &data));
  if (ok && GetLastError() != ERROR_NO_MORE_FILES)
    ok = FALSE;
  FindClose(it);
  return ok;
}
#ifndef TEST_BUILD
static BOOL power(BOOL restart) {
  HANDLE token;
  TOKEN_PRIVILEGES p = {0};
  if (!OpenProcessToken(GetCurrentProcess(),
                        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
    return FALSE;
  p.PrivilegeCount = 1;
  p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
  BOOL ok =
      LookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &p.Privileges[0].Luid) &&
      AdjustTokenPrivileges(token, FALSE, &p, 0, NULL, NULL) &&
      GetLastError() == ERROR_SUCCESS;
  CloseHandle(token);
  return ok &&
         InitiateSystemShutdownW(
             NULL, L"RetroBridge: save your work. Run shutdown -a to cancel.",
             60, FALSE, restart);
}
#endif
static void request(Channel *c, HWND owner) {
  DWORD op;
  WCHAR path[MAX_PATH];
  if (!readnum(c, &op))
    return;
  InterlockedExchange(&lastContact, GetTickCount());
  if (op == 23) {
    number(c, 0x52420501); // RB 0.5 live system reports and requests
    return;
  }
  if (op == 22) {
    DWORD id, before, after;
    if (number(c, 0) && readnum(c, &id) && readnum(c, &before) &&
        readnum(c, &after))
      number(c, queueSystem(owner, id, before, after) ? 0 : 3);
    return;
  }
  if (op == 21) {
    number(c, PostMessageW(owner, WM_APP + 20, 0, 0) ? 0 : 3);
    return;
  }
  if (op == 20 || (op >= 24 && op <= 31)) {
    static CpuSample cpu;
    static WCHAR data[RB_REPORT_CHARS];
    if (!systemSection(data, op == 20 ? -1 : (int)op - 24, &cpu)) {
      number(c, 3);
      return;
    }
    DWORD bytes = 2 * lstrlenW(data);
    if (number(c, 0) && number(c, bytes))
      io(c, data, bytes, TRUE);
    return;
  }
  if (op == 8) {
    DWORD timestamp;
    if (readnum(c, &timestamp)) {
      InterlockedExchange(&backupTime, timestamp);
      number(c, (DWORD)backupPending);
    }
    return;
  }
  if (op == 9) {
    InterlockedExchange(&backupPending, 0);
    number(c, 0);
    return;
  }
  if (op == 1) {
    number(c, gamesMask());
    return;
  }
  if (op == 36) {
    for (int i = 0; i < 4; i++) {
      LPCWSTR name = L"";
      if (libraryPath(FALSE, i, path)) {
        name = path;
        for (WCHAR *p = path; *p; p++)
          if (*p == L'\\')
            name = p + 1;
      }
      DWORD n = lstrlenW(name);
      if (!number(c, n) || !io(c, (void *)name, 2 * n, TRUE))
        return;
    }
    return;
  }
  if (op == 32) {
    number(c, 0x52420600);
    return;
  }
  if (op == 2 || op == 33) {
    put(c, op == 33);
    return;
  }
  if (op == 3 || op == 34) {
    if (rbFolder(path, L"\\Outbox") && walk(c, path, L"", TRUE, 0, op == 34))
      number(c, 0);
    return;
  }
  if (op == 4 || op == 35) {
    DWORD count = 0;
    for (unsigned i = 0; i < (op == 35 ? 8 : COUNT(saves)); i++) {
      if (i >= 4) {
        if (!libraryPath(TRUE, i - 4, path))
          continue;
      } else if (FAILED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0,
                                         path)) ||
                 !add(path, L"\\") || !add(path, saves[i]))
        return;
      if (!directory(path))
        continue;
      WCHAR prefix[] = {L'0' + i, L'/', 0};
      if (!walk(c, path, prefix, FALSE, 0, op == 35))
        return;
      count++;
    }
    if (number(c, 0))
      number(c, count);
    return;
  }
#ifndef TEST_BUILD
  if (op == 5) {
    DWORD id;
    if (!readnum(c, &id) || !gamePath(id, path)) {
      number(c, 2);
      return;
    }
    number(c, (INT_PTR)ShellExecuteW(NULL, L"open", path, NULL, NULL,
                                     SW_SHOWNORMAL) > 32
                  ? 0
                  : 2);
    return;
  }
  if (op == 6 || op == 7) {
    number(c, power(op == 6) ? 0 : 2);
    return;
  }
#endif
  number(c, 2);
}
DWORD WINAPI rbServer(LPVOID owner) {
  InterlockedExchange(&serverState, -1);
  WSADATA ws;
  HCRYPTPROV provider;
  unsigned char key[32];
  if (!rbLoad(key) || WSAStartup(MAKEWORD(2, 2), &ws) ||
      !CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_FULL,
                            CRYPT_VERIFYCONTEXT))
    return 1;
#ifdef TEST_BUILD
  rbAddress = rbSource = htonl(INADDR_LOOPBACK);
#endif
  BYTE id[32];
  if (!mbedtls_sha256(key, sizeof(key), id, 0))
    setAppPair(id);
  mbedtls_ssl_config config;
  mbedtls_ssl_config_init(&config);
  if (mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER,
                                  MBEDTLS_SSL_TRANSPORT_STREAM,
                                  MBEDTLS_SSL_PRESET_DEFAULT) ||
      mbedtls_ssl_conf_psk(&config, key, sizeof(key),
                           (const unsigned char *)"RetroBridge", 11))
    return 1;
  SecureZeroMemory(key, sizeof(key));
  mbedtls_ssl_conf_rng(&config, randomBytes, (void *)provider);
  struct sockaddr_in addr = {0};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(PORT);
  addr.sin_addr.s_addr = rbAddress;
  for (;;) {
    InterlockedExchange(&serverState, 1);
    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    BOOL exclusive = TRUE;
    setsockopt(server, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char *)&exclusive,
               sizeof(exclusive));
    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) ||
        listen(server, 4)) {
      closesocket(server);
      Sleep(1500);
      continue;
    }
    for (;;) {
      struct sockaddr_in peer;
      int len = sizeof(peer);
      InterlockedExchange(&serverState, 2);
      SOCKET s = accept(server, (struct sockaddr *)&peer, &len);
      if (s == INVALID_SOCKET)
        break;
      if (peer.sin_addr.s_addr == rbSource) {
        DWORD timeout = 15000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout,
                   sizeof(timeout));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&timeout,
                   sizeof(timeout));
        int yes = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&yes, sizeof(yes));
        Channel channel;
        mbedtls_ssl_init(&channel);
        if (!mbedtls_ssl_setup(&channel, &config)) {
          mbedtls_ssl_set_bio(&channel, &s, transmit, receive, NULL);
          if (!mbedtls_ssl_handshake(&channel)) {
            request(&channel, (HWND)owner);
            mbedtls_ssl_close_notify(&channel);
          }
        }
        mbedtls_ssl_free(&channel);
      }
      closesocket(s);
    }
    closesocket(server);
    Sleep(3000);
  }
}
