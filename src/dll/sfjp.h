/* SpellForce Platinum Edition (Steam, SpellForce.exe 2021 build) Japanese patch - shared declarations */
#pragma once
#include <windows.h>
#include <stdint.h>

/* ---- game addresses: image base 0x400000 in the file, but the exe is ASLR-relocated ---- */
extern uintptr_t g_base;
#define A(x) (g_base + ((uintptr_t)(x) - 0x400000))

#define A_TEXTCOPY_CALL   0x6a7cb5   /* text db load: call memcpy(dst, record+0x36, 0x200) */
#define A_TEXTCOPY_CALL2  0x6c43a5   /* the same in the second text database loader (0x6c42d0) */
#define A_MEMCPY          0xad09f0
#define A_STR_FROMA       0x7dd7f0   /* wstring::wstring(const char*)  thiscall, ret 4 */
#define A_STR_TONARROW    0x7ddd70   /* char *wstring::to_narrow()      thiscall (wcstombs into +0xc) */
#define A_NAME_SITE       0x71333b   /* return address of wstring(const char*) for a hero's shown name (the stored name stays English) */
#define A_FREE            0xacd5c3   /* free(p)   cdecl */
#define A_ALLOC           0xacd5ba   /* malloc(n) cdecl */
#define A_STR_RESERVE     0x7de690   /* wstring::reserve(n)            thiscall, ret 4 */
#define A_STR_AT          0x7ddac0   /* wchar *wstring::at(i)           thiscall, ret 4 */
#define A_STR_LENGTH      0x7de350   /* int wstring::length()           thiscall */
#define A_LAYOUT          0xb56bc0   /* TextObj::Layout */
#define A_LAYOUT_GETCHAR  0xb56dcc   /* call wstring::at in the per-character loop */
#define A_LAYOUT_WRAP     0xb5761f   /* cmp eax,0x20 / jne nowrap: word wrap decision after a character */
#define A_LAYOUT_NL       0xb5770a   /* new line */
#define A_LAYOUT_NOWRAP   0xb5773f
#define A_ITER_NEXT       0xb57ea0   /* bool TextIter::Next() thiscall (skips %cRRGGBB / %d) */
#define A_FONT_ADVANCE    0xb566f0   /* int Font::Advance(wchar)        thiscall, ret 4 */
#define A_FONT_QUAD       0xb56480   /* bool Font::Quad(wchar, mode, out) thiscall, ret 0xc */
#define A_TEXMGR          0xd8b2f4   /* texture manager*: +0x150708 entries (0x40 each), +0 = IDirect3DTexture9* (bound by SetTexture) */

/* font object (size 0x1fa4): +0 mesh*, +4 outline mesh*, +0x14 glyphs[0x20..0xff] (0x24 each),
   +0x1f94/+0x1f98/+0x1f9c metrics, +0x1fa0 float letter spacing */
typedef struct { float u0, v0, uw, vh, adv, xoff, yoff, w, h; } Glyph;
#define FONT_GLYPH(f, c) ((Glyph *)((uint8_t *)(f) + 0x14 + ((c) - 0x20) * 0x24))
#define FONT_SPACING(f) (*(float *)((uint8_t *)(f) + 0x1fa0))
#define SLOT_CODE 0x7f               /* DEL: never in real text; borrowed for each Japanese glyph */

/* Japanese characters live in the game's 16-bit strings as 0x4e00 + JIS index (EUC-JP row/col);
   that range has no case mapping, so towupper()/towlower() leave it alone */
#define JP_BASE 0x4e00
#define JP_COUNT (94 * 94)
#define IS_JP(c) ((unsigned)((c) - JP_BASE) < JP_COUNT)

#ifdef SFJP_TEST
extern int g_test;
void dlog(const char *fmt, ...);
#else
#define g_test 0
#define dlog(...) ((void)0)
#endif

extern HMODULE g_self;
void patch_bytes(uintptr_t at, const void *b, int n);
void patch_jmp(uintptr_t at, void *to);
void patch_call(uintptr_t at, void *to);
int  check_bytes(uintptr_t at, const char *hex);
void *iat_hook(const char *dll, const char *func, void *repl);
void vt_patch(void **vt, int i, void *repl, void **orig);
void game_dir(char *out, int n);          /* folder of SpellForce.exe, with trailing '\' */

/* ---- text.c ---- */
void text_init(void);
int  euc_lead(const uint8_t *s);

/* ---- moviesub.c ---- */
void moviesub_init(void);

/* ---- font.c ---- */
void font_init(void);
void font_device(void *dev);              /* IDirect3DDevice9* once created */

#ifdef SFJP_TEST
/* ---- testio.c ---- */
void testio_init(void);
void testio_present(void *dev);
void testio_wrap_dinput(void *di);
void testio_window(HWND w);
void save_bmp(const char *path, int w, int h, const uint8_t *bits, int pitch);
void font_dump(const char *dir);         /* atlases + glyph tables -> dir */
#endif
