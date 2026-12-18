/* SpellForce 2 Japanese patch: entry point and patch helpers */
#define SF2JP_SIGS_TABLE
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

/* ---------- 検索式：場所はすべて実行時にメモリから探す（固定アドレスなし） ---------- */
uintptr_t g_addr[S_COUNT];
static uint8_t *g_img;
static DWORD g_imgsize;
static IMAGE_SECTION_HEADER *section(const char *name)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_img + ((IMAGE_DOS_HEADER *)g_img)->e_lfanew);
    IMAGE_SECTION_HEADER *sh = IMAGE_FIRST_SECTION(nt);
    int i;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (!strncmp((char *)sh[i].Name, name, 8)) return &sh[i];
    return NULL;
}
static int parse_pat(const char *p, uint8_t *v, uint8_t *m)
{
    int n = 0;
    unsigned x;
    while (*p && n < 256) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { m[n] = 0; v[n++] = 0; p += 2; continue; }
        if (sscanf(p, "%2x", &x) != 1) break;
        m[n] = 1; v[n++] = (uint8_t)x; p += 2;
    }
    return n;
}
/* .text から一意に一致する場所を探す。0 = 見つからない／一意でない */
static uintptr_t sig_find(const Sig *g)
{
    IMAGE_SECTION_HEADER *t = section(".text");
    uint8_t v[256], m[256];
    int n = parse_pat(g->pat, v, m), j;
    uint8_t *lo, *hi, *p, *hit = NULL;
    if (!t || n < 4) return 0;
    lo = g_img + t->VirtualAddress; hi = lo + t->Misc.VirtualSize - n;
    for (p = lo; p <= hi; p++) {
        if (p[0] != v[0] && m[0]) continue;
        for (j = 0; j < n; j++) if (m[j] && p[j] != v[j]) break;
        if (j < n) continue;
        if (hit) return 0;
        hit = p;
    }
    if (!hit) return 0;
    hit += g->off;
    if (g->kind == 2) {
        if (*hit != 0xe8) return 0;
        return (uintptr_t)hit + 5 + *(int32_t *)(hit + 1);
    }
    return (uintptr_t)hit;
}
int sigs_init(void)
{
    int i, ok = 1;
    g_img = (uint8_t *)GetModuleHandleA(NULL);
    g_imgsize = ((IMAGE_NT_HEADERS *)(g_img + ((IMAGE_DOS_HEADER *)g_img)->e_lfanew))->OptionalHeader.SizeOfImage;
    for (i = 0; i < S_COUNT; i++) {
        g_addr[i] = sig_find(&g_sigs[i]);
        dlog("sig %s = %08x", g_sigs[i].name, (unsigned)g_addr[i]);
        if (!g_addr[i]) ok = 0;
    }
    return ok;
}
/* .rdata/.data から中身で探す（一つ目） */
uintptr_t data_find(const void *b, int n)
{
    static const char *secs[] = { ".rdata", ".data" };
    int k;
    for (k = 0; k < 2; k++) {
        IMAGE_SECTION_HEADER *s = section(secs[k]);
        uint8_t *lo, *hi, *p;
        if (!s) continue;
        lo = g_img + s->VirtualAddress; hi = lo + s->Misc.VirtualSize - n;
        for (p = lo; p <= hi; p++) if (*p == *(const uint8_t *)b && !memcmp(p, b, n)) return (uintptr_t)p;
    }
    return 0;
}
/* .data の中で値 v を持つ 4 バイト境界の場所（一つだけのときだけ） */
uintptr_t data_ptr_to(uintptr_t v)
{
    IMAGE_SECTION_HEADER *s = section(".data");
    uint32_t *p, *e, *hit = NULL;
    if (!s || !v) return 0;
    p = (uint32_t *)(g_img + s->VirtualAddress); e = p + s->Misc.VirtualSize / 4;
    for (; p < e; p++) if (*p == (uint32_t)v) { if (hit) return 0; hit = p; }
    return (uintptr_t)hit;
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
/* SpellForce2DemonsofthePast.exe is wrapped by SteamStub: .text is still encrypted while DllMain runs,
   so the code patches wait for the game's first Direct3DCreate9 call (game code, already decrypted). */
static void late_init(void)
{
    static LONG once;
    if (InterlockedExchange(&once, 1)) return;
    dlog("late init");
    if (!sigs_init()) dlog("sigs: some not found (those patches are skipped)");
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
    return !_stricmp(s, "SpellForce2DemonsofthePast.exe");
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
