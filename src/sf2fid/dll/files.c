/* file-open redirection: the game looks for loose files with FindFirstFileA/CreateFileA before its .pak
   archives, so "base\..." / "addon1\..." requests are answered from SF2JP\cache\ (built by this DLL)
   or SF2JP\data\ (shipped files) when such a file exists. Game files are never touched. */
#include "sf2jp.h"
#include <stdio.h>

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
    if (_strnicmp(in, "base", 4) && _strnicmp(in, "addon1", 6) && _strnicmp(in, "addon2", 6)) return 0;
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

static HANDLE WINAPI h_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    char p[MAX_PATH];
    if (!(a & GENERIC_WRITE) && lookup(n, p)) {
        dlog("redirect %s -> %s", n, p);
        return o_CreateFileA(p, a, s, sa, c, f, t);
    }
    return o_CreateFileA(n, a, s, sa, c, f, t);
}
static DWORD WINAPI h_GetFileAttributesA(LPCSTR n)
{
    char p[MAX_PATH];
    if (lookup(n, p)) return o_GetFileAttributesA(p);
    return o_GetFileAttributesA(n);
}
static HANDLE WINAPI h_FindFirstFileA(LPCSTR n, LPWIN32_FIND_DATAA d)
{
    char p[MAX_PATH];
    if (lookup(n, p)) return o_FindFirstFileA(p, d);
    return o_FindFirstFileA(n, d);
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
}
