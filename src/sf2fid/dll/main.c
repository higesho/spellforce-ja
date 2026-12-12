/* SpellForce 2 Japanese patch: entry point and patch helpers */
#include "sf2jp.h"
#include <stdio.h>
#include <stdarg.h>
#include <d3d9.h>

void proxy_init(void);
HRESULT WINAPI real_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u);

HMODULE g_self;
char g_dir[MAX_PATH], g_jpdir[MAX_PATH];

#ifdef SF2JP_TEST
int g_test;
static FILE *g_log;
static CRITICAL_SECTION g_logcs;
void dlog(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    EnterCriticalSection(&g_logcs);
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log); fflush(g_log);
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
    b[0] = op; *(int32_t *)(b + 1) = (int32_t)((uintptr_t)to - (at + 5));
    patch_bytes(at, b, 5);
}
void patch_jmp(uintptr_t at, void *to) { patch_rel(at, 0xe9, to); }
void patch_call(uintptr_t at, void *to) { patch_rel(at, 0xe8, to); }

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

/* ---------- D3D9: device creation ---------- */
static HRESULT (STDMETHODCALLTYPE *o_CreateDevice)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
#ifdef SF2JP_TEST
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
#ifdef SF2JP_TEST
    if (SUCCEEDED(hr) && out && *out && g_test) {
        g_devvt = *(void ***)*out;
        vt_patch(g_devvt, 17, (void *)h_Present, (void **)&o_Present);
        testio_window(w);
        CreateThread(NULL, 0, vt_watch, NULL, 0, NULL);
    }
#endif
    return hr;
}
static IDirect3D9 *(WINAPI *o_Direct3DCreate9)(UINT);
/* SpellForce2FaithInDestiny.exe is wrapped by SteamStub: .text is still encrypted while DllMain runs,
   so the code patches wait for the game's first Direct3DCreate9 call (game code, already decrypted). */
static void late_init(void)
{
    static LONG once;
    if (InterlockedExchange(&once, 1)) return;
    dlog("late init");
    wrap_init();
    fonts_init();
    itemname_init();
    files_late_init();
}
static IDirect3D9 *WINAPI h_Direct3DCreate9(UINT v)
{
    IDirect3D9 *d;
    late_init();
    d = o_Direct3DCreate9(v);
    if (d) vt_patch(*(void ***)d, 16, (void *)h_CreateDevice, (void **)&o_CreateDevice);
    return d;
}

HRESULT WINAPI p_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u)
{
    HRESULT hr = real_DirectInput8Create(h, v, r, o, u);
#ifdef SF2JP_TEST
    if (g_test && SUCCEEDED(hr) && o && *o) testio_wrap_dinput(*o);
#endif
    return hr;
}

static int is_target_exe(void)
{
    char p[MAX_PATH], *s;
    GetModuleFileNameA(NULL, p, MAX_PATH);
    s = strrchr(p, '\\'); s = s ? s + 1 : p;
    return !_stricmp(s, "SpellForce2FaithInDestiny.exe");
}

static void init(void)
{
    char *s;
    GetModuleFileNameA(NULL, g_dir, MAX_PATH);
    s = strrchr(g_dir, '\\'); if (s) s[1] = 0;
    lstrcpyA(g_jpdir, g_dir); lstrcatA(g_jpdir, "SF2JP\\");
    lstrcpyA(g_cachedir, g_jpdir); lstrcatA(g_cachedir, "cache\\");
#ifdef SF2JP_TEST
    {
        char buf[MAX_PATH];
        InitializeCriticalSection(&g_logcs);
        if (GetEnvironmentVariableA("SF2JP_LOG", buf, sizeof buf)) g_log = fopen(buf, "w");
        g_test = GetEnvironmentVariableA("SF2JP_TEST", buf, sizeof buf) > 0 && buf[0] == '1';
        dlog("sf2jp start test %d", g_test);
        if (g_test) testio_init();
    }
#endif
    o_Direct3DCreate9 = (IDirect3D9 *(WINAPI *)(UINT))iat_hook("d3d9.dll", "Direct3DCreate9", (void *)h_Direct3DCreate9);
    files_init();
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
