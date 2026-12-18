/* SpellForce 2 Japanese patch */
#pragma once
#include <windows.h>
#include <stdint.h>

extern HMODULE g_self;
extern char g_dir[MAX_PATH];     /* game folder with trailing backslash */
extern char g_jpdir[MAX_PATH];   /* <game>\SF2JP\ */
extern char g_cachedir[MAX_PATH]; /* <game>\SF2JP\cache\ */
HANDLE real_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t);

void patch_bytes(uintptr_t at, const void *b, int n);
void patch_jmp(uintptr_t at, void *to);
void patch_call(uintptr_t at, void *to);
int check_bytes(uintptr_t at, const char *hex);
void *iat_hook(const char *dll, const char *func, void *repl);
#include "sigs.h"
extern uintptr_t g_addr[S_COUNT];
uintptr_t data_find(const void *b, int n);
uintptr_t data_ptr_to(uintptr_t v);
void vt_patch(void **vt, int i, void *repl, void **orig);

#ifdef SF2JP_TEST
extern int g_test;
void dlog(const char *fmt, ...);
#else
#define dlog(...) ((void)0)
#endif

void files_init(void);
void files_late_init(void);
void wrap_init(void);
void fonts_init(void);
void cff_init(void);
void moviesub_init(void);
void itemname_init(void);
void cff_prepare(const char *rel);

/* testio.c (test build only) */
void testio_init(void);
void testio_present(void *dev);
void testio_wrap_dinput(void *di);
void testio_window(HWND w);
