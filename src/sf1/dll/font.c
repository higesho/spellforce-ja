/* Japanese glyphs.

   A game font (0x1fa4 bytes) has 224 glyphs (0x20-0xff) cut out of one texture (+ an optional
   outline texture drawn under it with the same glyph boxes). The glyph table is built from the
   texture pixels (0xb583a0), and texts are laid out by TextObj::Layout (0xb56bc0), which looks
   glyphs up inline and draws codes >= 0x100 as '?'.

   For every font texture we make a larger texture ("atlas"): the original pixels stay at the
   same texel position (top-left), Japanese glyphs are drawn on demand into the free area with
   GDI from an embedded Noto Serif JP. The engine itself scales UVs by image size / texture size,
   so the original glyph table stays as it is and our glyphs use original-image units too.
   During layout each Japanese code is handed over as code 0x7f (DEL) after its glyph has been
   copied into slot 0x7f of the font; Font::Advance is replaced to know Japanese widths.

   Note: the textures are stored upside down (TGA bottom-up rows); v0 is the glyph's top. */
#include "sfjp.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <d3d9.h>

#define A_BUILD_CALL 0xb55bbb   /* call Font::BuildGlyphs (0xb583a0) inside the constructor */
#define A_BUILD      0xb583a0

typedef void (__fastcall *BuildFn)(void *font, void *edx);
typedef uint16_t *(__fastcall *AtFn)(void *str, void *edx, int i);

int text_jp_count(void);

/* ---------- engine textures ---------- */
static IDirect3DTexture9 **tex_slot(int id)
{
    uint8_t *mgr = *(uint8_t **)A(A_TEXMGR);
    uint8_t *ent;
    if (!mgr || id < 0 || id >= *(int *)(mgr + 0x15070c)) return NULL;
    ent = *(uint8_t **)(mgr + 0x150708);
    return (IDirect3DTexture9 **)(ent + id * 0x40);
}
static int mesh_tex(void *mesh)
{
    if (!mesh) return -1;
    return *(int *)(*(uint8_t **)((uint8_t *)mesh + 0x24) + 0x3c);
}

/* ---------- atlas ---------- */
typedef struct {
    int tid, otid;                          /* engine texture ids (main, outline or -1) */
    IDirect3DTexture9 *orig, *oorig;        /* original textures (kept for later glyph builds) */
    IDirect3DTexture9 *tex, *otex;          /* our atlases */
    int W, H;                               /* original size */
    int SW, SH;                             /* atlas size */
    int cell, cols, rows, ncell, next;      /* glyph cells */
    int em, pad, outl, yoff, adv;           /* Japanese glyph metrics (pixels) */
    uint32_t fill, ofill;                   /* RGB of the text / outline */
    int16_t *slot;                          /* JIS index -> glyph index, -1 none */
    Glyph *g;
    HFONT hf;
} Atlas;

#define MAXATLAS 32
static Atlas g_at[MAXATLAS];
static int g_nat;
static HANDLE g_fontmem;
static float g_emk = 1.30f;      /* Japanese em / Latin cap height */

static Atlas *atlas_find(int tid)
{
    int i;
    for (i = 0; i < g_nat; i++) if (g_at[i].tid == tid) return &g_at[i];
    return NULL;
}

static void swap_in(Atlas *a, int ours)
{
    IDirect3DTexture9 **s = tex_slot(a->tid), **o = tex_slot(a->otid);
    if (s) { s[0] = ours ? a->tex : a->orig; if (s[1] == (ours ? a->orig : a->tex)) s[1] = s[0]; }
    if (o && a->otid >= 0 && a->otex) { o[0] = ours ? a->otex : a->oorig; if (o[1] == (ours ? a->oorig : a->otex)) o[1] = o[0]; }
}

/* ink box of glyph c in a texture: rows/cols in glyph-box coordinates (row 0 = top of glyph) */
typedef struct { int top, bot, left, right, n; double r, g, b; } Ink;
static int ink_of(IDirect3DTexture9 *t, int W, Glyph *gl, Ink *k)
{
    D3DLOCKED_RECT lr;
    int x0 = (int)floor(gl->u0 * W + 0.5), bw = (int)(gl->w + 0.5), bh = (int)(gl->h + 0.5);
    int rtop = (int)floor(gl->v0 * W + 0.5) - 1;          /* memory row of the glyph's top */
    int x, y;
    memset(k, 0, sizeof *k);
    k->top = 9999; k->left = 9999; k->bot = -1; k->right = -1;
    if (!t || FAILED(IDirect3DTexture9_LockRect(t, 0, &lr, NULL, D3DLOCK_READONLY))) return 0;
    for (y = 0; y < bh; y++) {
        int row = rtop - y;
        if (row < 0 || row >= W) continue;
        for (x = 0; x < bw; x++) {
            uint32_t p = ((uint32_t *)((uint8_t *)lr.pBits + row * lr.Pitch))[x0 + x];
            if ((p >> 24) < 128) continue;
            if (y < k->top) k->top = y;
            if (y + 1 > k->bot) k->bot = y + 1;
            if (x < k->left) k->left = x;
            if (x + 1 > k->right) k->right = x + 1;
            k->r += (p >> 16) & 255; k->g += (p >> 8) & 255; k->b += p & 255; k->n++;
        }
    }
    IDirect3DTexture9_UnlockRect(t, 0);
    if (k->n) { k->r /= k->n; k->g /= k->n; k->b /= k->n; }
    return k->n > 0;
}

static IDirect3DTexture9 *make_atlas(IDirect3DTexture9 *src, int W, int H, int SW, int SH)
{
    IDirect3DDevice9 *dev = NULL;
    IDirect3DTexture9 *t = NULL;
    D3DLOCKED_RECT ls, ld;
    int y;
    if (FAILED(IDirect3DTexture9_GetDevice(src, &dev))) return NULL;
    if (FAILED(IDirect3DDevice9_CreateTexture(dev, SW, SH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, NULL))) {
        IDirect3DDevice9_Release(dev);
        return NULL;
    }
    IDirect3DDevice9_Release(dev);
    if (SUCCEEDED(IDirect3DTexture9_LockRect(t, 0, &ld, NULL, 0))) {
        for (y = 0; y < SH; y++) memset((uint8_t *)ld.pBits + y * ld.Pitch, 0, SW * 4);
        if (SUCCEEDED(IDirect3DTexture9_LockRect(src, 0, &ls, NULL, D3DLOCK_READONLY))) {
            for (y = 0; y < H; y++) memcpy((uint8_t *)ld.pBits + y * ld.Pitch, (uint8_t *)ls.pBits + y * ls.Pitch, W * 4);
            IDirect3DTexture9_UnlockRect(src, 0);
        }
        IDirect3DTexture9_UnlockRect(t, 0);
    }
    return t;
}

static Atlas *atlas_create(uint8_t *font, int tid, int otid)
{
    IDirect3DTexture9 **s = tex_slot(tid), **o = otid >= 0 ? tex_slot(otid) : NULL;
    D3DSURFACE_DESC d;
    Atlas *a;
    Ink ih, io;
    int capt, capb, need, perrow, i;
    if (g_nat >= MAXATLAS || !s || !*s) return NULL;
    if (FAILED(IDirect3DTexture9_GetLevelDesc(*s, 0, &d)) || d.Format != D3DFMT_A8R8G8B8) {
        dlog("atlas: texture %d format %d not supported", tid, s && *s ? (int)d.Format : -1);
        return NULL;
    }
    a = &g_at[g_nat];
    memset(a, 0, sizeof *a);
    a->tid = tid; a->otid = otid;
    a->orig = *s; a->oorig = o ? *o : NULL;
    a->W = d.Width; a->H = d.Height;
    /* metrics from 'H' */
    if (!ink_of(a->orig, a->W, FONT_GLYPH(font, 'H'), &ih)) return NULL;
    capt = (int)FONT_GLYPH(font, 'H')->yoff + ih.top;
    capb = (int)FONT_GLYPH(font, 'H')->yoff + ih.bot;      /* baseline, line-relative */
    a->fill = ((int)ih.r << 16) | ((int)ih.g << 8) | (int)ih.b;
    a->outl = 0;
    if (a->oorig && ink_of(a->oorig, a->W, FONT_GLYPH(font, 'H'), &io)) {
        a->outl = ((io.right - io.left) - (ih.right - ih.left) + 1) / 2;
        if (a->outl < 1) a->outl = 1;
        if (a->outl > 4) a->outl = 4;
        a->ofill = ((int)io.r << 16) | ((int)io.g << 8) | (int)io.b;
    }
    a->em = (int)floor((capb - capt) * g_emk + 0.5);
    if (a->em < 8) a->em = 8;
    a->pad = a->outl + 1;
    a->cell = a->em + 2 * a->pad;
    a->yoff = capb - (int)floor(a->em * 0.88 + 0.5) - a->pad;  /* box top, line-relative */
    a->adv = a->em + 1;
    /* atlas: original at the top-left, Japanese cells everywhere else */
    need = text_jp_count() + 800;
    a->SW = a->W <= 512 ? 2048 : 4096;
    perrow = a->SW / a->cell;
    {
        int beside = (a->SW - a->W) / a->cell * (a->H / a->cell);   /* cells right of the original */
        int rest = need - beside, below;
        if (rest < 0) rest = 0;
        below = (rest + perrow - 1) / perrow;
        a->SH = (a->H / a->cell) * a->cell + (below + 1) * a->cell;
        if (a->SH < a->H) a->SH = a->H;
        a->SH = (a->SH + 15) & ~15;
    }
    a->cols = perrow;
    a->rows = a->SH / a->cell;
    a->ncell = a->cols * a->rows;
    a->tex = make_atlas(a->orig, a->W, a->H, a->SW, a->SH);
    if (a->oorig) a->otex = make_atlas(a->oorig, a->W, a->H, a->SW, a->SH);
    if (!a->tex || (a->oorig && !a->otex)) {
        dlog("atlas: CreateTexture failed %dx%d", a->SW, a->SH);
        if (a->tex) IDirect3DTexture9_Release(a->tex);
        if (a->otex) IDirect3DTexture9_Release(a->otex);
        return NULL;
    }
    a->slot = (int16_t *)malloc(JP_COUNT * sizeof(int16_t));
    for (i = 0; i < JP_COUNT; i++) a->slot[i] = -1;
    a->g = (Glyph *)calloc(a->ncell, sizeof(Glyph));
    a->hf = CreateFontW(-a->em, 0, 0, 0, FW_NORMAL, 0, 0, 0, SHIFTJIS_CHARSET, OUT_TT_PRECIS,
                        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"SFJP Serif");
    g_nat++;
    swap_in(a, 1);
    dlog("atlas tex %d/%d %dx%d -> %dx%d capH %d base %d em %d outl %d fill %06x/%06x cells %d",
         tid, otid, a->W, a->H, a->SW, a->SH, capb - capt, capb, a->em, a->outl, a->fill, a->ofill, a->ncell);
    return a;
}

/* is cell k (column/row) free of the original texture? */
static int cell_xy(Atlas *a, int k, int *x, int *y)
{
    int cx = k % a->cols, cy = k / a->cols;
    *x = cx * a->cell; *y = cy * a->cell;
    if (*x < a->W && *y < a->H) return 0;
    return *y + a->cell <= a->SH;
}

/* ---------- glyph rendering ---------- */
static HDC g_dc;
static uint8_t *g_buf;
static int g_bufn;

static WCHAR jis_to_wchar(int idx)
{
    char e[2];
    WCHAR w = 0;
    e[0] = (char)(0xa1 + idx / 94);
    e[1] = (char)(0xa1 + idx % 94);
    if (!MultiByteToWideChar(20932, MB_ERR_INVALID_CHARS, e, 2, &w, 1)) return 0;
    return w;
}

/* coverage (0..255) of the glyph in a cell x cell bitmap, pen at (pad, pad + ascent) */
static void render(Atlas *a, WCHAR ch, uint8_t *cov)
{
    GLYPHMETRICS gm;
    MAT2 m = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
    DWORD n;
    int asc = (int)floor(a->em * 0.88 + 0.5), x, y, pitch;
    memset(cov, 0, a->cell * a->cell);
    if (!g_dc) g_dc = CreateCompatibleDC(NULL);
    SelectObject(g_dc, a->hf);
    n = GetGlyphOutlineW(g_dc, ch, GGO_GRAY8_BITMAP, &gm, 0, NULL, &m);
    if (n == GDI_ERROR || n == 0) return;
    if ((int)n > g_bufn) { free(g_buf); g_buf = (uint8_t *)malloc(n); g_bufn = n; }
    GetGlyphOutlineW(g_dc, ch, GGO_GRAY8_BITMAP, &gm, n, g_buf, &m);
    pitch = (gm.gmBlackBoxX + 3) & ~3;
    for (y = 0; y < (int)gm.gmBlackBoxY; y++) {
        int ty = a->pad + asc - gm.gmptGlyphOrigin.y + y;
        if (ty < 0 || ty >= a->cell) continue;
        for (x = 0; x < (int)gm.gmBlackBoxX; x++) {
            int tx = a->pad + gm.gmptGlyphOrigin.x + x, v;
            if (tx < 0 || tx >= a->cell) continue;
            v = g_buf[y * pitch + x] * 255 / 64;
            cov[ty * a->cell + tx] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
}

static void put_cell(IDirect3DTexture9 *t, Atlas *a, int x, int y, const uint8_t *cov, uint32_t rgb)
{
    D3DLOCKED_RECT lr;
    RECT r;
    int i, j;
    r.left = x; r.right = x + a->cell; r.top = y; r.bottom = y + a->cell;
    if (FAILED(IDirect3DTexture9_LockRect(t, 0, &lr, &r, 0))) return;
    for (j = 0; j < a->cell; j++) {                 /* upside down like the TGA rows */
        uint32_t *row = (uint32_t *)((uint8_t *)lr.pBits + (a->cell - 1 - j) * lr.Pitch);
        for (i = 0; i < a->cell; i++) row[i] = ((uint32_t)cov[j * a->cell + i] << 24) | rgb;
    }
    IDirect3DTexture9_UnlockRect(t, 0);
}

static void dilate(Atlas *a, const uint8_t *src, uint8_t *dst, int r)
{
    int x, y, dx, dy, n = a->cell;
    for (y = 0; y < n; y++)
        for (x = 0; x < n; x++) {
            int m = 0;
            for (dy = -r; dy <= r; dy++)
                for (dx = -r; dx <= r; dx++) {
                    int xx = x + dx, yy = y + dy, v;
                    if (xx < 0 || yy < 0 || xx >= n || yy >= n) continue;
                    if (dx * dx + dy * dy > r * r + r) continue;
                    v = src[yy * n + xx];
                    if (v > m) m = v;
                }
            dst[y * n + x] = (uint8_t)m;
        }
}

static Glyph *jp_glyph(Atlas *a, int idx)
{
    int k, x, y;
    WCHAR ch;
    Glyph *g;
    uint8_t *cov, *dil;
    if (a->slot[idx] >= 0) return &a->g[a->slot[idx]];
    ch = jis_to_wchar(idx);
    if (!ch) return NULL;
    for (;;) {
        if (a->next >= a->ncell) return NULL;            /* atlas full */
        k = a->next++;
        if (cell_xy(a, k, &x, &y)) break;
    }
    cov = (uint8_t *)malloc(a->cell * a->cell * 2);
    dil = cov + a->cell * a->cell;
    render(a, ch, cov);
    put_cell(a->tex, a, x, y, cov, a->fill);
    if (a->otex) {
        dilate(a, cov, dil, a->outl);
        put_cell(a->otex, a, x, y, dil, a->ofill);
    }
    free(cov);
    g = &a->g[k];
    /* UVs in atlas units */
    g->u0 = (float)x / a->SW;
    g->uw = (float)a->cell / a->SW;
    g->v0 = (float)(y + a->cell) / a->SH;
    g->vh = (float)a->cell / a->SH;
    g->adv = (float)a->adv;
    g->xoff = (float)-a->pad;
    g->yoff = (float)a->yoff;
    g->w = (float)a->cell;
    g->h = (float)a->cell;
    a->slot[idx] = (int16_t)k;
    return g;
}

static Atlas *font_atlas(uint8_t *font)
{
    return atlas_find(mesh_tex(*(void **)font));
}

/* ---------- hooks ---------- */
static void __fastcall h_build(uint8_t *font, void *edx)
{
    int t0 = mesh_tex(*(void **)font), t1 = mesh_tex(*(void **)(font + 4));
    Atlas *a = atlas_find(t0);
    if (a) swap_in(a, 0);
    ((BuildFn)A(A_BUILD))(font, NULL);
    if (!a) a = atlas_create(font, t0, t1);
    else swap_in(a, 1);
    if (a) {   /* original glyph UVs -> atlas units (the original image sits at the atlas' top-left) */
        float sx = (float)a->W / a->SW, sy = (float)a->H / a->SH;
        int c;
        for (c = 0x20; c < 0x100; c++) {
            Glyph *g = FONT_GLYPH(font, c);
            g->u0 *= sx; g->uw *= sx; g->v0 *= sy; g->vh *= sy;
        }
    }

#ifdef SFJP_TEST
    {
        const char *cs = "AH";
        for (; *cs; cs++) {
            Glyph *g = FONT_GLYPH(font, *cs);
            dlog("  font %p '%c' u %.4f v %.4f uw %.4f vh %.4f adv %.1f xo %.1f yo %.1f w %.1f h %.1f", font, *cs,
                 g->u0, g->v0, g->uw, g->vh, g->adv, g->xoff, g->yoff, g->w, g->h);
        }
    }
#endif
}

/* per-character fetch in TextObj::Layout; ebp of Layout is passed for the text object */
static uint16_t g_slotchar = SLOT_CODE;
#ifdef SFJP_TEST
/* test builds: log every distinct laid-out string that still contains English words (work/drawn.txt) */
typedef int (__fastcall *LenFn)(void *str, void *edx);
static void log_drawn(void *str)
{
    static uint32_t seen[65536];
    static FILE *f;
    WCHAR w[1024];
    int n = ((LenFn)A(A_STR_LENGTH))(str, NULL), i, k = 0, eng = 0, run = 0;
    uint32_t h = 2166136261u;
    char u8[4096];
    if (n <= 0) return;
    if (n > 1000) n = 1000;
    for (i = 0; i < n; i++) {
        uint16_t c = *((AtFn)A(A_STR_AT))(str, NULL, i);
        h = (h ^ c) * 16777619u;
        if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') { if (++run >= 3) eng = 1; } else run = 0;
        if (IS_JP(c)) {
            char b[2]; WCHAR u = '?';
            b[0] = (char)(0xa1 + (c - JP_BASE) / 94); b[1] = (char)(0xa1 + (c - JP_BASE) % 94);
            MultiByteToWideChar(20932, 0, b, 2, &u, 1);
            w[k++] = u;
        } else w[k++] = c;
    }
    if (!eng) return;
    if (seen[h & 0xffff] == (h | 1)) return;
    seen[h & 0xffff] = h | 1;
    if (!f) {
        char p[MAX_PATH], *e = getenv("SFJP_DRAWN");
        if (!e) return;
        strcpy(p, e);
        f = fopen(p, "ab");
        if (!f) return;
    }
    k = WideCharToMultiByte(CP_UTF8, 0, w, k, u8, sizeof u8 - 2, NULL, NULL);
    u8[k++] = 10;
    fwrite(u8, 1, k, f);
    fflush(f);
}
#endif
static uint16_t *__cdecl layout_char(void *str, int i, uint8_t *lebp)
{
    uint16_t *p = ((AtFn)A(A_STR_AT))(str, NULL, i);
#ifdef SFJP_TEST
    if (i == 0) log_drawn(str);
#endif
    if (IS_JP(*p)) {
        uint8_t *obj = *(uint8_t **)(lebp - 0x18);
        uint8_t *font = *(uint8_t **)(obj + 0x10);
        Atlas *a = font_atlas(font);
        Glyph *g = a ? jp_glyph(a, *p - JP_BASE) : NULL;
        *FONT_GLYPH(font, SLOT_CODE) = g ? *g : *FONT_GLYPH(font, '?');
        return &g_slotchar;
    }
    return p;
}
static __declspec(naked) void h_layout_char(void)
{
    __asm {
        push ebp
        push dword ptr [esp + 8]
        push ecx
        call layout_char
        add esp, 12
        ret 4
    }
}


/* ---------- word wrap: break between Japanese characters, with kinsoku ---------- */
typedef int (__fastcall *IterNextFn)(void *it, void *edx);
static uint8_t g_nostart[(JP_COUNT + 7) / 8], g_noend[(JP_COUNT + 7) / 8];
static uintptr_t g_wrap_nl, g_wrap_no;

static void kin_set(uint8_t *bits, const wchar_t *s)
{
    for (; *s; s++) {
        char b[4];
        BOOL bad = FALSE;
        int n = WideCharToMultiByte(20932, 0, s, 1, b, sizeof b, NULL, NULL);
        if (n == 2 && (uint8_t)b[0] >= 0xa1 && (uint8_t)b[1] >= 0xa1) {
            int k = ((uint8_t)b[0] - 0xa1) * 94 + ((uint8_t)b[1] - 0xa1);
            bits[k >> 3] |= 1 << (k & 7);
        }
        (void)bad;
    }
}
static int kin_has(const uint8_t *bits, uint16_t c)
{
    unsigned k = c - JP_BASE;
    return k < JP_COUNT && (bits[k >> 3] >> (k & 7)) & 1;
}
static int can_break(uint16_t a, uint16_t b)
{
    if (a == ' ') return 1;
    if (b == ' ' || b == '\n') return 0;
    if (!IS_JP(a) && !IS_JP(b)) return 0;
    if (kin_has(g_nostart, b) || (b < 0x80 && strchr(".,!?:;)]}%", b))) return 0;
    if (kin_has(g_noend, a) || (a < 0x80 && strchr("([{", a))) return 0;
    if (a < 0x80 && b < 0x100 && !IS_JP(b)) return 0;
    if (!IS_JP(a) && a >= 0x30 && a <= 0x39 && 0) return 0;
    return 1;
}
static float char_w(uint8_t *font, uint16_t c)
{
    Glyph *g = NULL;
    if (IS_JP(c)) {
        Atlas *a = font_atlas(font);
        g = a ? jp_glyph(a, c - JP_BASE) : NULL;
        if (!g) c = '?';
    }
    if (!g) {
        if (c < 0x20) c = 0x20;
        if (c >= 0x100) c = '?';
        g = FONT_GLYPH(font, c);
    }
    return (float)(int)(g->adv + FONT_SPACING(font));
}
/* called after the character at the iterator [ebp-0x8c] has been placed; 1 = start a new line */
static int __cdecl wrap_decide(uint8_t *lebp)
{
    uint8_t *it0 = lebp - 0x8c, it[0x40];
    uint8_t *obj = *(uint8_t **)(lebp - 0x18);
    uint8_t *font = *(uint8_t **)(obj + 0x10);
    float limit = *(float *)(lebp - 0x64), x = *(float *)(lebp - 0x5c);
    uint16_t cur, prev, c;
    int first = 1;
    cur = *((AtFn)A(A_STR_AT))(*(void **)it0, NULL, *(int *)(it0 + 4));
    if (cur == '\n') return 1;
    if (limit == 0.0f) return 0;
    memcpy(it, it0, 0x24);
    prev = cur;
    while (((IterNextFn)A(A_ITER_NEXT))(it, NULL)) {
        c = *((AtFn)A(A_STR_AT))(*(void **)it, NULL, *(int *)(it + 4));
        if (first) {
            if (!can_break(cur, c)) return 0;
            first = 0;
        } else if (c == ' ' || c == '\n' || can_break(prev, c)) {
            break;
        }
        x += char_w(font, c);
        prev = c;
    }
    return !first && x > limit;
}
static __declspec(naked) void h_wrap(void)
{
    __asm {
        pushad
        sub esp, 128
        movups [esp], xmm0
        movups [esp + 16], xmm1
        movups [esp + 32], xmm2
        movups [esp + 48], xmm3
        movups [esp + 64], xmm4
        movups [esp + 80], xmm5
        movups [esp + 96], xmm6
        movups [esp + 112], xmm7
        push ebp
        call wrap_decide
        add esp, 4
        mov [esp + 128 + 28], eax
        movups xmm0, [esp]
        movups xmm1, [esp + 16]
        movups xmm2, [esp + 32]
        movups xmm3, [esp + 48]
        movups xmm4, [esp + 64]
        movups xmm5, [esp + 80]
        movups xmm6, [esp + 96]
        movups xmm7, [esp + 112]
        add esp, 128
        popad
        test eax, eax
        jz nowrap
        jmp dword ptr [g_wrap_nl]
    nowrap:
        jmp dword ptr [g_wrap_no]
    }
}

static int __fastcall h_advance(uint8_t *font, void *edx, uint16_t c)
{
    Glyph *g = NULL;
    if (IS_JP(c)) {
        Atlas *a = font_atlas(font);
        g = a ? jp_glyph(a, c - JP_BASE) : NULL;
        if (!g) c = '?';
    }
    if (!g) {
        if (c < 0x20) c = 0x20;
        g = FONT_GLYPH(font, c);
    }
    return (int)(g->adv + FONT_SPACING(font));
}

void font_device(void *dev) { }

#ifdef SFJP_TEST
void font_dump(const char *dir)
{
    int i;
    for (i = 0; i < g_nat; i++) {
        Atlas *a = &g_at[i];
        D3DLOCKED_RECT lr;
        char p[MAX_PATH];
        sprintf(p, "%s/atlas%d_%d.bmp", dir, i, a->tid);
        if (SUCCEEDED(IDirect3DTexture9_LockRect(a->tex, 0, &lr, NULL, D3DLOCK_READONLY))) {
            save_bmp(p, a->SW, a->SH, (uint8_t *)lr.pBits, lr.Pitch);
            IDirect3DTexture9_UnlockRect(a->tex, 0);
        }
        {
            IDirect3DTexture9 **s = tex_slot(a->tid);
            dlog("atlas %d tid %d slot now %p/%p ours %p orig %p", i, a->tid, s ? s[0] : 0, s ? s[1] : 0, a->tex, a->orig);
        }
    }
}
#endif

void font_init(void)
{
    HRSRC r;
    if (!check_bytes(A(A_BUILD_CALL), "e8 e0 27 00 00 8b c6 5e") ||
        !check_bytes(A(A_LAYOUT_GETCHAR), "e8 ?? ?? ?? ?? 8b 4e 10") ||
        !check_bytes(A(A_FONT_ADVANCE), "55 8b ec 0f b7 55 08 56 be 20 00 00") ||
        !check_bytes(A(A_LAYOUT_WRAP), "83 f8 20 0f 85 17 01 00 00 f3 0f 10 45 9c")) {
        dlog("font: unknown exe, not patched");
        return;
    }
    r = FindResourceA(g_self, MAKEINTRESOURCEA(1), "SFJP");
    if (r) {
        DWORD n = 0;
        g_fontmem = AddFontMemResourceEx(LockResource(LoadResource(g_self, r)), SizeofResource(g_self, r), NULL, &n);
    }
    dlog("font resource %p", g_fontmem);
    patch_call(A(A_BUILD_CALL), (void *)h_build);
    patch_call(A(A_LAYOUT_GETCHAR), (void *)h_layout_char);
    patch_jmp(A(A_FONT_ADVANCE), (void *)h_advance);
    kin_set(g_nostart, L"\x3001\x3002\xff0c\xff0e\x30fb\xff1a\xff1b\xff1f\xff01\x30fc\x2026\x2025\x300d\x300f\xff09\x3011\x3015\xff3d\xff5d\x3009\x300b\x201d\x2019\x3041\x3043\x3045\x3047\x3049\x3063\x3083\x3085\x3087\x308e\x30a1\x30a3\x30a5\x30a7\x30a9\x30c3\x30e3\x30e5\x30e7\x30ee\x30f5\x30f6\x309d\x309e\x30fd\x30fe\x3005\x301c\xff5e\xff05");
    kin_set(g_noend, L"\x300c\x300e\xff08\x3010\x3014\xff3b\xff5b\x3008\x300a\x201c\x2018");
    g_wrap_nl = A(A_LAYOUT_NL);
    g_wrap_no = A(A_LAYOUT_NOWRAP);
    patch_jmp(A(A_LAYOUT_WRAP), (void *)h_wrap);
}
