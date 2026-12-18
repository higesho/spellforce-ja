/* file-open redirection: the game looks for loose files with FindFirstFileA/CreateFileA before its .pak
   archives, so "base\..." / "addon1\..." requests are answered from SF2JP\cache\ (built by this DLL)
   or SF2JP\data\ (shipped files) when such a file exists. Game files are never touched. */
#include "sf2jp.h"
#include <stdio.h>
#include <stddef.h>

static HANDLE (WINAPI *o_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static DWORD (WINAPI *o_GetFileAttributesA)(LPCSTR);
static HANDLE (WINAPI *o_FindFirstFileA)(LPCSTR, LPWIN32_FIND_DATAA);
char g_cachedir[MAX_PATH];

HANDLE real_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    return (o_CreateFileA ? o_CreateFileA : CreateFileA)(n, a, s, sa, c, f, t);
}

/* "./base/data/english.cff" -> "base\data\english.cff"; NULL when not under base\ or addon1\ */
static int norm(const char *in, char *out, int n)
{
    int i = 0;
    while (in[0] == '.' && (in[1] == '/' || in[1] == '\\')) in += 2;
    if (_strnicmp(in, "base", 4) && _strnicmp(in, "addon1", 6) && _strnicmp(in, "addon2", 6) && _strnicmp(in, "addon3", 6) && _strnicmp(in, "dlc", 3)) return 0;
    for (; *in && i < n - 1; in++) out[i++] = *in == '/' ? '\\' : *in;
    out[i] = 0;
    return 1;
}

static int lookup(const char *name, char *out)
{
    char rel[MAX_PATH];
    if (!name || !norm(name, rel, MAX_PATH)) return 0;
    cff_prepare(rel);
    _snprintf(out, MAX_PATH, "%s%s", g_cachedir, rel); out[MAX_PATH - 1] = 0;
    if (o_GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1;
    _snprintf(out, MAX_PATH, "%sdata\\%s", g_jpdir, rel); out[MAX_PATH - 1] = 0;
    if (o_GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1;
    return 0;
}

/* Save names. The game turns its wide strings into UTF-8 and calls the A file APIs, and Windows reads
   those bytes in the ANSI code page: a Japanese save or avatar name became a broken file name (on a
   Japanese system even ".sav" was lost, so the save never showed up). A path with UTF-8 bytes goes
   through the W API instead; a part that is not UTF-8 (a Japanese user folder from SHGetFolderPathA)
   stays in the ANSI code page. Found names with non-ASCII characters are handed back as UTF-8. */
static int has_hi(const char *s)
{
    for (; s && *s; s++) if ((unsigned char)*s >= 0x80) return 1;
    return 0;
}

static int to_wide(const char *s, wchar_t *w, int n)
{
    wchar_t *o = w;
    int left = n;
    if (!has_hi(s)) return 0;
    while (*s) {
        const char *e = s;
        int len, k;
        while (*e && *e != '\\' && *e != '/') e++;
        len = (int)(e - s);
        if (len) {
            k = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, len, o, left - 1);
            if (k <= 0) k = MultiByteToWideChar(CP_ACP, 0, s, len, o, left - 1);
            if (k <= 0) return 0;
            o += k; left -= k;
        }
        if (*e) {
            if (left < 2) return 0;
            *o++ = (wchar_t)(unsigned char)*e; left--; e++;
        }
        s = e;
    }
    *o = 0;
    return 1;
}

static void find_to_a(const WIN32_FIND_DATAW *w, LPWIN32_FIND_DATAA a)
{
    const wchar_t *q;
    int hi = 0;
    memcpy(a, w, offsetof(WIN32_FIND_DATAA, cFileName));
    for (q = w->cFileName; *q; q++) if (*q >= 0x80) hi = 1;
    if (!WideCharToMultiByte(hi ? CP_UTF8 : CP_ACP, 0, w->cFileName, -1, a->cFileName, MAX_PATH, NULL, NULL))
        a->cFileName[0] = 0;
    if (!WideCharToMultiByte(CP_ACP, 0, w->cAlternateFileName, -1, a->cAlternateFileName, 14, NULL, NULL))
        a->cAlternateFileName[0] = 0;
}

static HANDLE WINAPI h_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    char p[MAX_PATH];
    if (!(a & GENERIC_WRITE) && lookup(n, p)) {
        dlog("redirect %s -> %s", n, p);
        return o_CreateFileA(p, a, s, sa, c, f, t);
    }
    {
        wchar_t w[MAX_PATH];
        if (to_wide(n, w, MAX_PATH)) return CreateFileW(w, a, s, sa, c, f, t);
    }
    return o_CreateFileA(n, a, s, sa, c, f, t);
}
static DWORD WINAPI h_GetFileAttributesA(LPCSTR n)
{
    char p[MAX_PATH];
    wchar_t w[MAX_PATH];
    if (lookup(n, p)) return o_GetFileAttributesA(p);
    if (to_wide(n, w, MAX_PATH)) return GetFileAttributesW(w);
    return o_GetFileAttributesA(n);
}
static HANDLE WINAPI h_FindFirstFileA(LPCSTR n, LPWIN32_FIND_DATAA d)
{
    char p[MAX_PATH];
    wchar_t w[MAX_PATH];
    WIN32_FIND_DATAW fw;
    HANDLE h;
    if (lookup(n, p)) return o_FindFirstFileA(p, d);
    if (!to_wide(n, w, MAX_PATH) && !MultiByteToWideChar(CP_ACP, 0, n, -1, w, MAX_PATH)) return o_FindFirstFileA(n, d);
    h = FindFirstFileW(w, &fw);
    if (h != INVALID_HANDLE_VALUE) find_to_a(&fw, d);
    return h;
}
static BOOL WINAPI h_FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA d)
{
    WIN32_FIND_DATAW fw;
    if (!FindNextFileW(h, &fw)) return FALSE;
    find_to_a(&fw, d);
    return TRUE;
}
static BOOL WINAPI h_DeleteFileA(LPCSTR n)
{
    wchar_t w[MAX_PATH];
    return to_wide(n, w, MAX_PATH) ? DeleteFileW(w) : DeleteFileA(n);
}
static BOOL WINAPI h_MoveFileA(LPCSTR a, LPCSTR b)
{
    wchar_t wa[MAX_PATH], wb[MAX_PATH];
    if (!has_hi(a) && !has_hi(b)) return MoveFileA(a, b);
    if (!to_wide(a, wa, MAX_PATH) && !MultiByteToWideChar(CP_ACP, 0, a, -1, wa, MAX_PATH)) return FALSE;
    if (!to_wide(b, wb, MAX_PATH) && !MultiByteToWideChar(CP_ACP, 0, b, -1, wb, MAX_PATH)) return FALSE;
    return MoveFileW(wa, wb);
}
static BOOL WINAPI h_CreateDirectoryA(LPCSTR n, LPSECURITY_ATTRIBUTES sa)
{
    wchar_t w[MAX_PATH];
    return to_wide(n, w, MAX_PATH) ? CreateDirectoryW(w, sa) : CreateDirectoryA(n, sa);
}
static BOOL WINAPI h_SetFileAttributesA(LPCSTR n, DWORD at)
{
    wchar_t w[MAX_PATH];
    return to_wide(n, w, MAX_PATH) ? SetFileAttributesW(w, at) : SetFileAttributesA(n, at);
}

/* The game's CRT _splitpath skips lead bytes of the ANSI code page. On a Japanese system the
   UTF-8 save name "...日記.sav" ends in byte 98h, a cp932 lead byte, so the '.' was taken as its
   trail byte: the list showed "....sav" and loading opened "....sav.sav". Path parts that are
   valid UTF-8 are split byte by byte; other parts (a cp932 user folder) keep the lead-byte rule. */
static int utf8_span(const unsigned char *p, const unsigned char *e)
{
    while (p < e) {
        int n;
        if (*p < 0x80) { p++; continue; }
        if (*p >= 0xc2 && *p <= 0xdf) n = 1;
        else if (*p >= 0xe0 && *p <= 0xef) n = 2;
        else if (*p >= 0xf0 && *p <= 0xf4) n = 3;
        else return 0;
        if (e - p <= n) return 0;
        for (p++; n; n--, p++) if ((*p & 0xc0) != 0x80) return 0;
    }
    return 1;
}

static void put_part(char *out, const char *a, const char *b)
{
    size_t n = (size_t)(b - a);
    if (!out) return;
    if (n > 255) n = 255;
    memcpy(out, a, n);
    out[n] = 0;
}

static void __cdecl my_splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
    const unsigned char *p = (const unsigned char *)path, *start, *sep = NULL, *dot = NULL;
    if (p[0] && p[1] == ':') {
        if (drive) { drive[0] = (char)p[0]; drive[1] = ':'; drive[2] = 0; }
        p += 2;
    } else if (drive) drive[0] = 0;
    start = p;
    while (*p) {
        const unsigned char *e = p;
        while (*e && *e != '\\' && *e != '/') e++;
        if (utf8_span(p, e)) {
            for (; p < e; p++) if (*p == '.') dot = p;
        } else {
            while (*p && *p != '\\' && *p != '/') {
                if (IsDBCSLeadByte(*p) && p[1]) { p += 2; continue; }
                if (*p == '.') dot = p;
                p++;
            }
        }
        if (*p) { sep = p; dot = NULL; p++; }
    }
    put_part(dir, (const char *)start, (const char *)(sep ? sep + 1 : start));
    start = sep ? sep + 1 : start;
    put_part(fname, (const char *)start, (const char *)(dot ? dot : p));
    put_part(ext, (const char *)(dot ? dot : p), (const char *)p);
}


/* _fullpath (used before a save is loaded) calls GetFullPathNameA, which read the UTF-8 name in
   the ANSI code page and broke it. Non-ASCII parts of the result are given back in UTF-8 when the
   caller gave them in UTF-8, otherwise in the ANSI code page as before. */
static DWORD WINAPI h_GetFullPathNameA(LPCSTR n, DWORD len, LPSTR buf, LPSTR *file)
{
    wchar_t w[MAX_PATH], full[MAX_PATH], *q;
    char out[MAX_PATH * 3], *o = out, tmp[MAX_PATH * 3];
    DWORD r;
    if (!to_wide(n, w, MAX_PATH)) return GetFullPathNameA(n, len, buf, file);
    r = GetFullPathNameW(w, MAX_PATH, full, NULL);
    if (!r || r >= MAX_PATH) return GetFullPathNameA(n, len, buf, file);
    for (q = full; *q;) {
        wchar_t *e = q;
        int k, hi = 0;
        while (*e && *e != L'\\' && *e != L'/') { if (*e >= 0x80) hi = 1; e++; }
        if (e > q) {
            k = 0;
            if (hi) {
                k = WideCharToMultiByte(CP_UTF8, 0, q, (int)(e - q), tmp, sizeof tmp - 1, NULL, NULL);
                tmp[k > 0 ? k : 0] = 0;
                if (k <= 0 || !strstr(n, tmp)) k = 0;
            }
            if (!k) k = WideCharToMultiByte(CP_ACP, 0, q, (int)(e - q), tmp, sizeof tmp - 1, NULL, NULL);
            if (k <= 0 || o - out + k >= MAX_PATH * 3 - 2) return GetFullPathNameA(n, len, buf, file);
            memcpy(o, tmp, k); o += k;
        }
        if (*e) *o++ = (char)*e++;
        q = e;
    }
    *o = 0;
    r = (DWORD)(o - out);
    if (r + 1 > len) return r + 1;
    memcpy(buf, out, r + 1);
    if (file) {
        char *f = strrchr(buf, '\\');
        *file = f ? f + 1 : buf;
    }
    return r;
}

void files_late_init(void)
{
    uintptr_t a = g_addr[S_SPLITPATH];
    if (a && check_bytes(a, "55 8b ec 51 51 83 65 fc 00 53 8b 5d 08 56 57 53 e8") &&
        check_bytes(a + 0x5e, "f6 82 ?? ?? ?? ?? 04")) {
        patch_jmp(a, (void *)my_splitpath);
        dlog("splitpath patched");
    }
}

void files_init(void)
{
    cff_init();
    o_GetFileAttributesA = GetFileAttributesA;
    o_FindFirstFileA = FindFirstFileA;
    o_CreateFileA = CreateFileA;
    iat_hook("KERNEL32.dll", "CreateFileA", (void *)h_CreateFileA);
    iat_hook("KERNEL32.dll", "GetFileAttributesA", (void *)h_GetFileAttributesA);
    iat_hook("KERNEL32.dll", "FindFirstFileA", (void *)h_FindFirstFileA);
    iat_hook("KERNEL32.dll", "FindNextFileA", (void *)h_FindNextFileA);
    iat_hook("KERNEL32.dll", "DeleteFileA", (void *)h_DeleteFileA);
    iat_hook("KERNEL32.dll", "MoveFileA", (void *)h_MoveFileA);
    iat_hook("KERNEL32.dll", "CreateDirectoryA", (void *)h_CreateDirectoryA);
    iat_hook("KERNEL32.dll", "SetFileAttributesA", (void *)h_SetFileAttributesA);
    iat_hook("KERNEL32.dll", "GetFullPathNameA", (void *)h_GetFullPathNameA);
}
