// Both peers hash each block. A matching staged block costs only a digest
// and a reply on retry. The sender holds its source open throughout.
#define RB_BLOCK (256u * 1024u)
static BYTE block[RB_BLOCK];
static BOOL blocks(Channel *c, HANDLE f, DWORD size, BOOL receiving) {
  DWORD existing = receiving ? GetFileSize(f, NULL) : 0;
  if (existing == INVALID_FILE_SIZE)
    return FALSE;
  for (DWORD pos = 0; pos < size;) {
    DWORD n = size - pos > RB_BLOCK ? RB_BLOCK : size - pos, done, need;
    BYTE hash[32], expected[32];
    if (receiving) {
      if (!io(c, expected, 32, FALSE))
        return FALSE;
      need = 1;
      if (pos + n <= existing) {
        if (!ReadFile(f, block, n, &done, NULL) || done != n ||
            mbedtls_sha256(block, n, hash, 0))
          return FALSE;
        need = memcmp(hash, expected, 32) != 0;
        if (need && SetFilePointer(f, -(LONG)n, NULL, FILE_CURRENT) ==
                        INVALID_SET_FILE_POINTER)
          return FALSE;
      }
      if (!number(c, need))
        return FALSE;
      if (need &&
          (!io(c, block, n, FALSE) || mbedtls_sha256(block, n, hash, 0) ||
           memcmp(hash, expected, 32) || !WriteFile(f, block, n, &done, NULL) ||
           done != n))
        return FALSE;
    } else {
      if (!ReadFile(f, block, n, &done, NULL) || done != n ||
          mbedtls_sha256(block, n, hash, 0) || !io(c, hash, 32, TRUE) ||
          !readnum(c, &need) || need > 1 || (need && !io(c, block, n, TRUE)))
        return FALSE;
    }
    pos += n;
  }
  return !receiving || SetEndOfFile(f);
}

static BOOL partialPath(WCHAR *tmp, LPCWSTR name) {
  BYTE hash[32];
  if (!rbFolder(tmp, L"\\Partial") || !add(tmp, L"\\") ||
      mbedtls_sha256((const BYTE *)name, 2 * lstrlenW(name), hash, 0))
    return FALSE;
  for (unsigned i = 0; i < 32; i++) {
    WCHAR hex[4];
    wsprintfW(hex, L"%02x", (unsigned)hash[i]);
    if (!add(tmp, hex))
      return FALSE;
  }
  return add(tmp, L".part");
}
