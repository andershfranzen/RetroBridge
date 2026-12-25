#pragma once
#include <windows.h>
BOOL rbFolder(WCHAR *folder, LPCWSTR leaf);
DWORD WINAPI rbServer(LPVOID window);
extern volatile LONG lastContact;
extern volatile LONG backupPending;
extern volatile LONG backupTime;
extern volatile LONG serverState;
extern LPCWSTR games[8];
extern LPCWSTR saves[4];
BOOL gamePath(DWORD id, WCHAR *path);
BOOL sendFile(LPCWSTR path);
void showPanel(HWND owner);
BOOL panelKeys(MSG *m);
void initPanel(void);
void closePanel(void);
extern WCHAR rbLocal[16], rbPeer[16], rbComputer[MAX_COMPUTERNAME_LENGTH+1];
extern DWORD rbAddress, rbSource;
BOOL rbLoad(BYTE *key);
BOOL rbImport(LPCWSTR exe, BOOL rollback);
BOOL libraryPath(BOOL save, int i, WCHAR *path);
BOOL librarySet(BOOL save, int i, WCHAR *path);
