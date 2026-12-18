/* ムービー（Bink）に日本語の字幕を出す。
   SpellForce2.exe の binkw32 の取り込み（IAT）を差し替える:
     BinkOpen          -> どのムービーか（字幕は SF2JP\movies_ja.txt。ゲームの外にあるので書き換えられる）
     BinkCopyToBuffer  -> Bink がフレームをゲームのバッファに写したあと、その上に字幕を描く（ムービーの画素で）
     BinkClose         -> ムービーを忘れる
   Bink は変わった所だけ写すことがあるので、字幕の下の画素は描く前に取っておき、次のフレームの前に戻す
   （ゲームは毎回テクスチャをロックし直すので、写す先の番地が変わっても戻す）。
   字: SF2JPont\sf2jp_serif.ttf（Noto Serif JP の一部、ファミリー名 "SF2JP Serif"）。

   movies_ja.txt（UTF-8）:
     == ムービー名（base/intro_0 = baseideo\intro_0.bik、addon1/Extro_1 = addon1ideo\Extro_1.bik）
     開始ms<TAB>終了ms<TAB>字幕（"\n" で改行）
   # で始まる行は注釈。 */
#include "sf2jp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shlwapi.h>
#include <shlwapi.h>

typedef unsigned char u8;
typedef struct { int t0, t1; wchar_t *s; } MSub;          /* ミリ秒 */
typedef struct { char name[48]; MSub *subs; int n, cap; } MMovie;
static MMovie *g_movies; static int g_nmovies;

typedef void *HBINK;
typedef HBINK (WINAPI *OpenFn)(const char *, unsigned);
typedef int (WINAPI *CopyFn)(HBINK, void *, int, unsigned, unsigned, unsigned, unsigned);
typedef void (WINAPI *CloseFn)(HBINK);
static OpenFn o_open;
static CopyFn o_copy;
static CloseFn o_close;

static HBINK g_bink;
static const MMovie *g_mv;
static int g_cur = -2;                 /* 下の g_mask に描いてある字幕の番号（-1: なし） */
static u8 *g_mask, *g_edge;            /* 字と縁の濃さ（g_mw x g_mh） */
static int g_mw, g_mh, g_my0;          /* 大きさ、ムービーの中の上端 */
static int g_bx0, g_bx1, g_by0, g_by1; /* 暗くする箱（g_mask の座標） */
static u8 *g_save; static int g_save_n, g_save_y0, g_save_h, g_saved; static void *g_save_dst;
static int g_fontreg;

static void load_subs(void)
{
    char path[MAX_PATH], line[2048];
    FILE *f;
    MMovie *cur = NULL;
    _snprintf(path, MAX_PATH, "%smovies_ja.txt", g_jpdir);
    f = fopen(path, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *p = line, *e;
        int t0, t1, n;
        wchar_t *w, *q, *r;
        if (!memcmp(p, "\xef\xbb\xbf", 3)) p += 3;
        e = p + strlen(p);
        while (e > p && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        if (!*p || *p == '#') continue;
        if (!strncmp(p, "== ", 3)) {
            MMovie *nm = (MMovie *)realloc(g_movies, (g_nmovies + 1) * sizeof *g_movies);
            if (!nm) break;
            g_movies = nm;
            cur = &g_movies[g_nmovies++];
            memset(cur, 0, sizeof *cur);
            strncpy(cur->name, p + 3, sizeof cur->name - 1);
            continue;
        }
        if (!cur) continue;
        t0 = strtol(p, &p, 10);
        if (*p++ != '\t') continue;
        t1 = strtol(p, &p, 10);
        if (*p++ != '\t' || t1 <= t0) continue;
        n = MultiByteToWideChar(CP_UTF8, 0, p, -1, NULL, 0);
        if (n <= 1) continue;
        w = (wchar_t *)malloc(n * sizeof *w);
        if (!w) break;
        MultiByteToWideChar(CP_UTF8, 0, p, -1, w, n);
        for (q = r = w; *q; q++) {              /* "\n" -> 改行 */
            if (q[0] == '\\' && q[1] == 'n') { *r++ = '\n'; q++; }
            else *r++ = *q;
        }
        *r = 0;
        if (cur->n == cur->cap) {
            MSub *ns = (MSub *)realloc(cur->subs, (cur->cap ? cur->cap * 2 : 16) * sizeof *ns);
            if (!ns) { free(w); break; }
            cur->subs = ns; cur->cap = cur->cap ? cur->cap * 2 : 16;
        }
        cur->subs[cur->n].t0 = t0; cur->subs[cur->n].t1 = t1; cur->subs[cur->n].s = w;
        cur->n++;
    }
    fclose(f);
    dlog("movies_ja.txt: %d movies", g_nmovies);
}

static void font_reg(void)
{
    char path[MAX_PATH];
    if (g_fontreg) return;
    g_fontreg = 1;
    _snprintf(path, MAX_PATH, "%sfont\\sf2jp_serif.ttf", g_jpdir);
    dlog("movie font %s: %d", path, AddFontResourceExA(path, FR_PRIVATE, 0));
}

/* ゲームはムービーの1枚（720x576）をウインドウいっぱいに引き伸ばして出す。画面での横の伸び ÷ 縦の伸び */
static HWND g_gwnd;
static BOOL CALLBACK find_wnd(HWND hw, LPARAM lp)
{
    DWORD pid; RECT r;
    GetWindowThreadProcessId(hw, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(hw) && GetClientRect(hw, &r) && r.right * r.bottom > 0) {
        RECT o;
        if (!g_gwnd || (GetClientRect(g_gwnd, &o), r.right * r.bottom > o.right * o.bottom)) g_gwnd = hw;
    }
    return TRUE;
}
static double screen_ratio(int w, int h)
{
    RECT r; double q;
    g_gwnd = NULL;
    EnumWindows(find_wnd, 0);
    if (!g_gwnd || !GetClientRect(g_gwnd, &r) || r.right <= 0 || r.bottom <= 0) return 1.0;
    q = ((double)r.right / w) / ((double)r.bottom / h);
    if (q < 0.5) q = 0.5;
    if (q > 4.0) q = 4.0;
    return q;
}

/* 字幕 k を g_mask / g_edge に描く（w x h のムービー）。字は横 q 倍の広さで描いてから 1/q に縮める
   （画面で横に q 倍伸びるので、見た目が正しい形になる） */
static void render_sub(int k, int w, int h)
{
    const MMovie *m = g_mv;
    BITMAPINFO bi; void *bits; HDC dc; HBITMAP bm, obm; HFONT f, of;
    RECT rc;
    int x, y, th, tw, fs = h * 26 / 576, pad, mh, W, rx;
    double q = screen_ratio(w, h);
    free(g_mask); free(g_edge); g_mask = g_edge = NULL;
    g_cur = k;
    if (k < 0 || !m) return;
    dlog("subtitle %d: movie %dx%d, screen ratio %.3f", k, w, h, q);
    if (fs < 14) fs = 14;
    pad = fs / 3;
    font_reg();
    dc = CreateCompatibleDC(NULL);
    f = CreateFontW(-fs, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS,
                    ANTIALIASED_QUALITY, DEFAULT_PITCH, L"SF2JP Serif");
    of = (HFONT)SelectObject(dc, f);
    W = (int)(w * q + 0.5);
    rx = (int)(2 / q + 0.5); if (rx < 1) rx = 1;
    rc.left = 0; rc.top = 0; rc.right = W - 4 * pad; rc.bottom = 0;
    DrawTextW(dc, m->subs[k].s, -1, &rc, DT_CENTER | DT_NOPREFIX | DT_WORDBREAK | DT_CALCRECT);
    th = rc.bottom - rc.top; tw = rc.right - rc.left;
    mh = th + 2 * pad;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -mh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm) { SelectObject(dc, of); DeleteObject(f); DeleteDC(dc); return; }
    obm = (HBITMAP)SelectObject(dc, bm);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    memset(bits, 0, (size_t)W * mh * 4);
    rc.left = (W - tw) / 2; rc.right = rc.left + tw; rc.top = pad; rc.bottom = pad + th;
    DrawTextW(dc, m->subs[k].s, -1, &rc, DT_CENTER | DT_NOPREFIX | DT_WORDBREAK);
    GdiFlush();
    g_mask = (u8 *)malloc((size_t)w * mh);
    g_edge = (u8 *)calloc((size_t)w * mh, 1);
    if (g_mask && g_edge) {
        /* 横を 1/q に（面積平均） */
        for (y = 0; y < mh; y++) {
            const u8 *src = (const u8 *)bits + (size_t)y * W * 4 + 1;
            for (x = 0; x < w; x++) {
                double a0 = x * q, a1 = (x + 1) * q, sum = 0;
                int i;
                for (i = (int)a0; i < W && i < (int)a1 + 1; i++) {
                    double l = i < a0 ? a0 : i, r = i + 1 > a1 ? a1 : i + 1;
                    if (r > l) sum += src[i * 4] * (r - l);
                }
                sum /= q;
                g_mask[y * w + x] = (u8)(sum > 255 ? 255 : sum);
            }
        }
        /* 縁: 字をふくらませたもの（画面で縦横ほぼ同じ太さになるよう横は rx 画素） */
        for (y = 0; y < mh; y++)
            for (x = 0; x < w; x++) {
                int dx, dy, v = 0;
                for (dy = -2; dy <= 2; dy++)
                    for (dx = -rx; dx <= rx; dx++) {
                        int xx = x + dx, yy = y + dy;
                        if (xx >= 0 && yy >= 0 && xx < w && yy < mh && g_mask[yy * w + xx] > v) v = g_mask[yy * w + xx];
                    }
                g_edge[y * w + x] = (u8)v;
            }
    }
    g_mw = w; g_mh = mh;
    /* 画面の下のほう（本編イントロは 640x480 の 420〜480 が黒帯。その真ん中あたり） */
    g_my0 = h * 450 / 480 - mh / 2;
    if (g_my0 + mh > h - 2) g_my0 = h - 2 - mh;
    if (g_my0 < 0) g_my0 = 0;
    g_bx0 = (int)((rc.left - fs / 2) / q); g_bx1 = (int)((rc.right + fs / 2) / q);
    if (g_bx0 < 0) g_bx0 = 0;
    if (g_bx1 > w) g_bx1 = w;
    g_by0 = pad - fs / 4; g_by1 = pad + th + fs / 4;
    if (g_by0 < 0) g_by0 = 0;
    if (g_by1 > mh) g_by1 = mh;
    SelectObject(dc, of); DeleteObject(f);
    SelectObject(dc, obm); DeleteObject(bm); DeleteDC(dc);
}

/* Bink のバッファの種類ごとの画素 */
static int bpp_of(unsigned type)
{
    switch (type) {
    case 3: case 4: case 5: case 6: return 4;
    case 1: case 2: return 3;
    case 7: case 8: case 9: case 10: case 11: case 12: return 2;
    }
    return 0;
}
static void get_px(const u8 *p, unsigned type, int *r, int *g, int *b)
{
    unsigned v;
    switch (type) {
    case 3: case 5: case 1: *b = p[0]; *g = p[1]; *r = p[2]; return;
    case 4: case 6: case 2: *r = p[0]; *g = p[1]; *b = p[2]; return;
    case 10: v = *(const unsigned short *)p; *r = (v >> 8) & 0xf8; *g = (v >> 3) & 0xfc; *b = (v << 3) & 0xf8; return;
    case 9: case 8: v = *(const unsigned short *)p; *r = (v >> 7) & 0xf8; *g = (v >> 2) & 0xf8; *b = (v << 3) & 0xf8; return;
    default: *r = *g = *b = 0;
    }
}
static void put_px(u8 *p, unsigned type, int r, int g, int b)
{
    switch (type) {
    case 3: case 5: case 1: p[0] = (u8)b; p[1] = (u8)g; p[2] = (u8)r; return;
    case 4: case 6: case 2: p[0] = (u8)r; p[1] = (u8)g; p[2] = (u8)b; return;
    case 10: *(unsigned short *)p = (unsigned short)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)); return;
    case 9: *(unsigned short *)p = (unsigned short)(((r & 0xf8) << 7) | ((g & 0xf8) << 2) | (b >> 3)); return;
    case 8: *(unsigned short *)p = (unsigned short)(0x8000 | ((r & 0xf8) << 7) | ((g & 0xf8) << 2) | (b >> 3)); return;
    }
}

#ifdef SF2JP_TEST
/* 試験: SFJP_MOVIE=名前 で最初に開くムービーをそれに替え、SFJP_MOVIEDUMP=ms,ms,... の時刻のフレーム
   （字幕を描いたあと）を <ゲーム>\_jp\capture\mv_<名前>_<ms>.bmp に書く */
static char g_dump[256]; static int g_dumped;
static void dump_frame(u8 *base, int pitch, unsigned type, int w, int h, int ms)
{
    char path[MAX_PATH]; BITMAPFILEHEADER fh; BITMAPINFOHEADER ih; HANDLE f; DWORD wr; int x, y, bpp = bpp_of(type);
    int stride = (w * 3 + 3) & ~3; u8 *row = (u8 *)calloc(stride, 1);
    {
        char nm[64], *q;
        lstrcpynA(nm, g_mv->name, sizeof nm);
        for (q = nm; *q; q++) if (*q == '/') *q = '_';
        _snprintf(path, MAX_PATH, "%s_jp\\capture\\mv_%s_%d.bmp", g_dir, nm, ms);
    }
    f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { free(row); return; }
    memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + stride * h;
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 24;
    WriteFile(f, &fh, sizeof fh, &wr, NULL); WriteFile(f, &ih, sizeof ih, &wr, NULL);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) { int r, g, b; get_px(base + y * pitch + x * bpp, type, &r, &g, &b); row[x * 3] = (u8)b; row[x * 3 + 1] = (u8)g; row[x * 3 + 2] = (u8)r; }
        WriteFile(f, row, stride, &wr, NULL);
    }
    CloseHandle(f); free(row);
    dlog("movie dump %s", path);
}
#endif

static HBINK WINAPI h_open(const char *name, unsigned flags)
{
    const char *b, *s;
    char nm[64]; int i, n;
    HBINK r;
#ifdef SF2JP_TEST
    static int once; static char alt[MAX_PATH]; char want[64];
    if (!once && !(flags & 0x00800000) && GetEnvironmentVariableA("SF2JP_MOVIE", want, sizeof want)) {
        once = 1;
        {   /* SF2JP_MOVIE=addon1/Extro_1 -> .\addon1\video\Extro_1.bik */
            char d[32], *sl = strchr(want, '/');
            if (sl) { *sl = 0; lstrcpynA(d, want, sizeof d); sl++; } else { lstrcpyA(d, "base"); sl = want; }
            wsprintfA(alt, ".\\%s\\video\\%s.bik", d, sl);
        }
        name = alt;
        GetEnvironmentVariableA("SF2JP_MOVIEDUMP", g_dump, sizeof g_dump); g_dumped = 0;
    }
#endif
    r = o_open(name, flags);
    g_bink = r; g_mv = NULL; g_cur = -2; g_saved = 0;
    if (flags & 0x00800000) return r;      /* 名前ではなくファイルハンドル */
    for (b = s = name; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    lstrcpyA(nm, (StrStrIA(name, "dlc\\") || StrStrIA(name, "dlc/")) ? "dlc/" : StrStrIA(name, "addon3") ? "addon3/" : StrStrIA(name, "addon2") ? "addon2/" : StrStrIA(name, "addon1") ? "addon1/" : "base/");
    for (i = lstrlenA(nm), n = 0; b[n] && b[n] != '.' && i < 63; n++) nm[i++] = b[n];
    nm[i] = 0;
    for (i = 0; i < g_nmovies; i++)
        if (!_stricmp(nm, g_movies[i].name)) { g_mv = &g_movies[i]; break; }
    dlog("BinkOpen %s %x -> %p %s", name, flags, r, g_mv ? "subtitled" : "");
    return r;
}

static void WINAPI h_close(HBINK b)
{
    if (b == g_bink) { g_bink = NULL; g_mv = NULL; g_saved = 0; free(g_save); g_save = NULL; g_save_n = 0; render_sub(-1, 0, 0); }
    o_close(b);
}

static int WINAPI h_copy(HBINK b, void *dest, int pitch, unsigned dh, unsigned dx, unsigned dy, unsigned flags)
{
    const MMovie *m = g_mv;
    unsigned type = flags & 0xf;
    int bpp = bpp_of(type), w, h, ms, k, x, y, ret;
    u8 *base;
    unsigned *hb = (unsigned *)b;
    if (b != g_bink || !m || !bpp || !dest) return o_copy(b, dest, pitch, dh, dx, dy, flags);
    w = (int)hb[0]; h = (int)hb[1];
    base = (u8 *)dest + (int)dy * pitch + (int)dx * bpp;
    /* 前のフレームで字幕を描いた所を元に戻す（Bink は変わらない所を写し直さないことがある） */
#ifdef SF2JP_TEST
    if (g_saved && g_save_dst != dest) { static int n; if (n++ < 5) dlog("bink dest moved %p -> %p", g_save_dst, dest); }
#endif
    /* SpellForce は書き込み先（テクスチャのロック先）が毎回変わることがあるので、先に関係なく戻す */
    if (g_saved)
        for (y = 0; y < g_save_h; y++) memcpy(base + (g_save_y0 + y) * pitch, g_save + (size_t)y * w * bpp, (size_t)w * bpp);
    g_saved = 0;
    ret = o_copy(b, dest, pitch, dh, dx, dy, flags);
    ms = hb[5] ? (int)((long long)(hb[3] ? hb[3] - 1 : 0) * 1000 * hb[6] / hb[5]) : 0;
    for (k = 0; k < m->n; k++) if (ms >= m->subs[k].t0 && ms < m->subs[k].t1) break;
    if (k == m->n) k = -1;
    if (k != g_cur) render_sub(k, w, h);
    if (k >= 0 && g_mask && g_edge && g_mw == w && g_my0 + g_mh <= h) {
        /* 描く所を取っておいてから描く */
        g_save_y0 = g_my0; g_save_h = g_mh;
        if (g_save_n < g_mh * w * bpp) { free(g_save); g_save_n = g_mh * w * bpp; g_save = (u8 *)malloc(g_save_n); }
        if (g_save) {
            for (y = 0; y < g_mh; y++) memcpy(g_save + (size_t)y * w * bpp, base + (g_my0 + y) * pitch, (size_t)w * bpp);
            g_saved = 1; g_save_dst = dest;
        }
        for (y = 0; y < g_mh; y++) {
            u8 *row = base + (g_my0 + y) * pitch;
            for (x = 0; x < w; x++) {
                int a = g_mask[y * w + x], e = g_edge[y * w + x], inbox = x >= g_bx0 && x < g_bx1 && y >= g_by0 && y < g_by1;
                int r, g, bl, mul;
                if (!a && !e && !inbox) continue;
                get_px(row + x * bpp, type, &r, &g, &bl);
                mul = inbox ? 256 * 2 / 5 : 256;
                mul = mul * (255 - e) / 255;
                r = r * mul >> 8; g = g * mul >> 8; bl = bl * mul >> 8;
                if (a) { r += (255 - r) * a / 255; g += (255 - g) * a / 255; bl += (255 - bl) * a / 255; }
                put_px(row + x * bpp, type, r, g, bl);
            }
        }
    }
#ifdef SF2JP_TEST
    if (g_dump[0]) {
        const char *s = g_dump; int i = 0;
        while (*s) {
            int t = atoi(s);
            if (!(g_dumped & (1 << i)) && ms >= t) { g_dumped |= 1 << i; dump_frame(base, pitch, type, w, h, t); }
            while (*s && *s != ',') s++;
            if (*s == ',') s++;
            i++;
        }
    }
    {
        static int logged;
        if (!logged) { logged = 1; dlog("BinkCopyToBuffer type %u bpp %d %dx%d pitch %d dh %u at %u,%u frame %u rate %u/%u",
                                       type, bpp, w, h, pitch, dh, dx, dy, hb[3], hb[5], hb[6]); }
    }
#endif
    return ret;
}

void moviesub_init(void)
{
    load_subs();
    if (!g_nmovies) return;
    o_open = (OpenFn)iat_hook("binkw32.dll", "_BinkOpen@8", (void *)h_open);
    o_copy = (CopyFn)iat_hook("binkw32.dll", "_BinkCopyToBuffer@28", (void *)h_copy);
    o_close = (CloseFn)iat_hook("binkw32.dll", "_BinkClose@4", (void *)h_close);
    if (!o_open || !o_copy || !o_close) {   /* 全部そろわなければ何もしない */
        if (o_open) iat_hook("binkw32.dll", "_BinkOpen@8", (void *)o_open);
        if (o_copy) iat_hook("binkw32.dll", "_BinkCopyToBuffer@28", (void *)o_copy);
        if (o_close) iat_hook("binkw32.dll", "_BinkClose@4", (void *)o_close);
    }
    dlog("moviesub %p %p %p", o_open, o_copy, o_close);
}
