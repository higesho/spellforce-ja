/* SpellForce Japanese patch: entry point, patch helpers, D3D9 hook chain */
#include "sfjp.h"
#include <stdio.h>
#include <stdarg.h>
#include <d3d9.h>

void proxy_init(void);
HRESULT WINAPI real_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u);

HMODULE g_self;
uintptr_t g_base;

#ifdef SFJP_TEST
/* 試験版だけ: SFJP_TEST=1 で試験の操作口、SFJP_LOG=<ファイル> で記録 */
int g_test;
static FILE *g_log;
static CRITICAL_SECTION g_logcs;

void dlog(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    EnterCriticalSection(&g_logcs);
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    LeaveCriticalSection(&g_logcs);
}
#endif

void patch_bytes(uintptr_t at, const void *b, int n)
{
    DWORD old;
    VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

static void patch_rel(uintptr_t at, uint8_t op, void *to)
{
    uint8_t b[5];
    b[0] = op;
    *(int32_t *)(b + 1) = (int32_t)((uintptr_t)to - (at + 5));
    patch_bytes(at, b, 5);
}
void patch_jmp(uintptr_t at, void *to) { patch_rel(at, 0xe9, to); }
void patch_call(uintptr_t at, void *to) { patch_rel(at, 0xe8, to); }

/* compare code bytes with a hex string ("e8 ?? ?? ?? ??" allowed) */
int check_bytes(uintptr_t at, const char *hex)
{
    const uint8_t *p = (const uint8_t *)at;
    while (*hex) {
        unsigned v;
        if (*hex == ' ') { hex++; continue; }
        if (hex[0] == '?') { hex += 2; p++; continue; }
        if (sscanf(hex, "%2x", &v) != 1) return 0;
        if (*p++ != (uint8_t)v) return 0;
        hex += 2;
    }
    return 1;
}

void *iat_hook(const char *dll, const char *func, void *repl)
{
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; imp->Name; imp++) {
        IMAGE_THUNK_DATA *names, *addrs;
        if (_stricmp((char *)(base + imp->Name), dll)) continue;
        names = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        addrs = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (!strcmp((char *)ibn->Name, func)) {
                void *old = (void *)addrs->u1.Function;
                DWORD prot;
                VirtualProtect(&addrs->u1.Function, 4, PAGE_READWRITE, &prot);
                addrs->u1.Function = (ULONG_PTR)repl;
                VirtualProtect(&addrs->u1.Function, 4, prot, &prot);
                return old;
            }
        }
    }
    return NULL;
}

void vt_patch(void **vt, int i, void *repl, void **orig)
{
    DWORD p;
    if (vt[i] == repl) return;
    VirtualProtect(&vt[i], 4, PAGE_EXECUTE_READWRITE, &p);
    if (orig) *orig = vt[i];
    vt[i] = repl;
    VirtualProtect(&vt[i], 4, p, &p);
}

void game_dir(char *out, int n)
{
    char *s;
    GetModuleFileNameA(NULL, out, n);
    s = strrchr(out, '\\');
    if (s) s[1] = 0;
}

/* ---------- D3D9: device creation ---------- */
static HRESULT (STDMETHODCALLTYPE *o_CreateDevice)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
#ifdef SFJP_TEST
static HRESULT (STDMETHODCALLTYPE *o_Present)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static void **g_devvt;
static HRESULT STDMETHODCALLTYPE h_Present(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r)
{
    testio_present(d);
    return o_Present(d, a, b, w, r);
}
static DWORD WINAPI vt_watch(LPVOID p)
{
    for (;;) {
        Sleep(500);
        if (g_devvt && g_devvt[17] != (void *)h_Present) vt_patch(g_devvt, 17, (void *)h_Present, (void **)&o_Present);
    }
    return 0;
}
#endif

static HRESULT STDMETHODCALLTYPE h_CreateDevice(IDirect3D9 *d3d, UINT ad, D3DDEVTYPE t, HWND w, DWORD fl, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out)
{
    HRESULT hr = o_CreateDevice(d3d, ad, t, w, fl, pp, out);
    dlog("CreateDevice hr %08x %dx%d windowed %d", hr, pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0, pp ? pp->Windowed : -1);
    if (SUCCEEDED(hr) && out && *out) {
        font_device(*out);
#ifdef SFJP_TEST
        if (g_test) {
            g_devvt = *(void ***)*out;
            vt_patch(g_devvt, 17, (void *)h_Present, (void **)&o_Present);
            testio_window(w);
            CreateThread(NULL, 0, vt_watch, NULL, 0, NULL);
        }
#endif
    }
    return hr;
}

static IDirect3D9 *(WINAPI *o_Direct3DCreate9)(UINT);
static IDirect3D9 *WINAPI h_Direct3DCreate9(UINT v)
{
    IDirect3D9 *d = o_Direct3DCreate9(v);
    if (d) vt_patch(*(void ***)d, 16, (void *)h_CreateDevice, (void **)&o_CreateDevice);
    return d;
}

/* the game loads d3d9.dll itself and asks GetProcAddress for Direct3DCreate9 */
static FARPROC (WINAPI *o_GetProcAddress)(HMODULE, LPCSTR);
static FARPROC WINAPI h_GetProcAddress(HMODULE m, LPCSTR name)
{
    FARPROC p = o_GetProcAddress(m, name);
    if (p && (uintptr_t)name > 0xffff && !strcmp(name, "Direct3DCreate9")) {
        o_Direct3DCreate9 = (IDirect3D9 *(WINAPI *)(UINT))p;
        return (FARPROC)h_Direct3DCreate9;
    }
    return p;
}

HRESULT WINAPI p_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u)
{
    HRESULT hr = real_DirectInput8Create(h, v, r, o, u);
#ifdef SFJP_TEST
    if (g_test && SUCCEEDED(hr) && o && *o) testio_wrap_dinput(*o);
#endif
    return hr;
}

static int is_target_exe(void)
{
    char p[MAX_PATH], *s;
    GetModuleFileNameA(NULL, p, MAX_PATH);
    s = strrchr(p, '\\');
    s = s ? s + 1 : p;
    return !_stricmp(s, "SpellForce.exe") || !_stricmp(s, "SpellForce_mod.exe");
}

static void init(void)
{
    g_base = (uintptr_t)GetModuleHandleA(NULL);
#ifdef SFJP_TEST
    {
        char buf[MAX_PATH];
        InitializeCriticalSection(&g_logcs);
        if (GetEnvironmentVariableA("SFJP_LOG", buf, sizeof buf)) g_log = fopen(buf, "w");
        g_test = GetEnvironmentVariableA("SFJP_TEST", buf, sizeof buf) > 0 && buf[0] == '1';
        dlog("sfjp start base %08x test %d", (unsigned)g_base, g_test);
        if (g_test) testio_init();
    }
#endif
    o_GetProcAddress = (FARPROC (WINAPI *)(HMODULE, LPCSTR))iat_hook("KERNEL32.dll", "GetProcAddress", (void *)h_GetProcAddress);
    text_init();
    font_init();
    moviesub_init();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        proxy_init();
        if (is_target_exe()) init();
    }
    return TRUE;
}
