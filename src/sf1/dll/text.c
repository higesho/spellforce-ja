#include <intrin.h>
/* Translation loading and 8-bit -> 16-bit string conversion.

   The game keeps its text database (data\GameData.cff, category 2016) in 512-byte records and
   copies the records of the selected language into memory at start-up (0x6a7be0). We hook that
   copy and put the Japanese text (EUC-JP) of the same text id in its place. The translation is
   read from SpellForceJP\text_ja.txt next to the game (UTF-8, "id<TAB>text"), so it stays editable.

   Every 8-bit string becomes a 16-bit string through wstring(const char*) (0x7dd7f0), which only
   widens the bytes. Our version turns each EUC-JP pair into one code 0x101 + JIS index, which the
   font code draws (font.c). */
#include "sfjp.h"
#include <stdio.h>
#include <stdlib.h>

static char *g_tr[65536];        /* text id -> EUC-JP text */
static int g_ntr;
static struct { char *en, *ja; } g_names[64];   /* "@English<TAB>Japanese": hero names stored in maps/saves */
static int g_nnames;
static uint8_t g_used[JP_COUNT];  /* JIS characters the translation uses */
static int g_nused;

int text_jp_count(void) { return g_nused; }

int euc_lead(const uint8_t *s)
{
    return s[0] >= 0xa1 && s[0] <= 0xfe && s[1] >= 0xa1 && s[1] <= 0xfe;
}

/* UTF-8 -> EUC-JP (JIS X 0208 only; anything else becomes '?') */
static char *utf8_to_euc(const char *u, int len)
{
    int wn = MultiByteToWideChar(CP_UTF8, 0, u, len, NULL, 0), i, k = 0;
    WCHAR *w = (WCHAR *)malloc((wn + 1) * sizeof(WCHAR));
    char *out = (char *)malloc(wn * 2 + 1);
    MultiByteToWideChar(CP_UTF8, 0, u, len, w, wn);
    for (i = 0; i < wn; i++) {
        WCHAR c = w[i];
        char b[8];
        int n;
        BOOL bad = FALSE;
        if (c == 0xff5e) c = 0x301c;          /* fullwidth tilde etc. -> the JIS code points of CP20932 */
        else if (c == 0xff0d) c = 0x2212;
        else if (c == 0x2225) c = 0x2016;
        else if (c == 0x2014) c = 0x2015;
        else if (c == 0xa0 || c == 0x09) c = ' ';
        if (c < 0x80) { out[k++] = (char)c; continue; }
        if (c == 0x3000) { out[k++] = (char)0xa1; out[k++] = (char)0xa1; continue; }
        n = WideCharToMultiByte(20932, 0, &c, 1, b, sizeof b, NULL, &bad);
        if (n == 2 && !bad && euc_lead((uint8_t *)b)) {
            int idx = ((uint8_t)b[0] - 0xa1) * 94 + ((uint8_t)b[1] - 0xa1);
            if (!g_used[idx]) { g_used[idx] = 1; g_nused++; }
            out[k++] = b[0]; out[k++] = b[1];
            continue;
        }
        n = WideCharToMultiByte(1252, 0, &c, 1, b, sizeof b, NULL, &bad);
        out[k++] = (n == 1 && !bad) ? b[0] : '?';
    }
    out[k] = 0;
    free(w);
    return out;
}

static void load_translation(void)
{
    char path[MAX_PATH];
    FILE *f;
    char *line = (char *)malloc(1 << 16);
    game_dir(path, MAX_PATH);
    strcat(path, "SpellForceJP\\text_ja.txt");
    f = fopen(path, "rb");
    if (!f) { dlog("no translation %s", path); free(line); return; }
    while (fgets(line, 1 << 16, f)) {
        char *p = line, *tab, *e;
        long id;
        if (!strncmp(p, "\xef\xbb\xbf", 3)) p += 3;
        if (*p == '#' || *p == '\r' || *p == '\n') continue;
        tab = strchr(p, '\t');
        if (!tab) continue;
        if (*p == '@') {                         /* "@English<TAB>Japanese": a hero name from map data */
            if (g_nnames < 64) {
                e = tab + 1 + strlen(tab + 1);
                while (e > tab + 1 && (e[-1] == '\n' || e[-1] == '\r')) e--;
                *tab = 0;
                g_names[g_nnames].en = _strdup(p + 1);
                g_names[g_nnames].ja = utf8_to_euc(tab + 1, (int)(e - tab - 1));
                g_nnames++;
            }
            continue;
        }
        id = strtol(p, &e, 10);
        if (e != tab || id < 0 || id > 65535) continue;
        tab++;
        e = tab + strlen(tab);
        while (e > tab && (e[-1] == '\n' || e[-1] == '\r')) e--;
        if (e == tab) continue;
        free(g_tr[id]);
        g_tr[id] = utf8_to_euc(tab, (int)(e - tab));
        if (strlen(g_tr[id]) > 511) {
            dlog("text %ld too long (%d bytes), cut", id, (int)strlen(g_tr[id]));
            int k = 0;                              /* cut at a character boundary */
            for (;;) {
                int n = euc_lead((uint8_t *)g_tr[id] + k) ? 2 : 1;
                if (k + n > 511) break;
                k += n;
            }
            g_tr[id][k] = 0;
        }
        g_ntr++;
    }
    fclose(f);
    free(line);
    dlog("translation: %d texts, %d names, %d kanji/kana", g_ntr, g_nnames, g_nused);
}

/* replaces memcpy(dst, record + 0x36, 0x200) in the text database loader */
static void *__cdecl h_textcopy(void *dst, const void *src, size_t n)
{
    uint16_t id = *(const uint16_t *)((const uint8_t *)src - 0x36);
    const char *t = g_tr[id];
    if (t && n == 0x200) {
        size_t l = strlen(t);
        memcpy(dst, t, l);
        memset((char *)dst + l, 0, n - l);
        return dst;
    }
    return memcpy(dst, src, n);
}

/* ---- wstring(const char*) ---- */
typedef void (__fastcall *ReserveFn)(void *self, void *edx, int n);

static int decode(const uint8_t *s, uint16_t *out)
{
    int n = 0;
    while (*s) {
        if (euc_lead(s)) {
            if (out) out[n] = (uint16_t)(JP_BASE + (s[0] - 0xa1) * 94 + (s[1] - 0xa1));
            s += 2;
        } else {
            if (out) out[n] = *s;
            s++;
        }
        n++;
    }
    return n;
}

/* where the game widens a hero's own name (the prologue hero's name comes from map data, not the text database) */
static uintptr_t g_name_site;
static void *__fastcall h_str_froma(uint32_t *self, void *edx, const char *s)
{
    int n;
    uintptr_t r = (uintptr_t)_ReturnAddress();
    if (s && r == g_name_site) {
        int i;
        for (i = 0; i < g_nnames; i++) if (!strcmp(s, g_names[i].en)) { s = g_names[i].ja; break; }
    }
    self[0] = self[1] = self[2] = self[3] = 0;
    n = s ? decode((const uint8_t *)s, NULL) : 0;
    ((ReserveFn)A(A_STR_RESERVE))(self, NULL, n);
    if (n) decode((const uint8_t *)s, (uint16_t *)self[0]);
    self[1] = n;
    return self;
}

/* ---- wstring::to_narrow (0x7ddd70) ----
   The game turns 16-bit strings back into 8 bits with wcstombs() when it packs them into script
   messages (cutscene and dialogue lines go through these). wcstombs fails on our Japanese codes and
   leaves an empty string, which shows as "(null)". Ours writes EUC-JP, which wstring(const char*)
   above turns back on the other side. */
typedef void (__cdecl *FreeFn)(void *p);
typedef void *(__cdecl *AllocFn)(size_t n);
static char *__fastcall h_tonarrow(uint32_t *self)
{
    const uint16_t *w = (const uint16_t *)self[0];
    int n = (int)self[1], i, k = 0;
    char *o;
    ((FreeFn)A(A_FREE))((void *)self[3]);
    o = (char *)((AllocFn)A(A_ALLOC))(n * 2 + 1);
    self[3] = (uint32_t)o;
    for (i = 0; i < n && w; i++) {
        uint16_t c = w[i];
        if (!c) break;
        if (IS_JP(c)) {
            int j = c - JP_BASE;
            o[k++] = (char)(0xa1 + j / 94);
            o[k++] = (char)(0xa1 + j % 94);
        } else o[k++] = c < 0x100 ? (char)c : '?';
    }
    o[k] = 0;
    return o;
}

#ifdef SFJP_TEST
typedef int (__fastcall *GetA)(void *self, void *edx, uint16_t id, char *buf, uint16_t n);
typedef void *(__fastcall *GetW)(void *self, void *edx, void *out, uint16_t id);
static GetA o_geta; static GetW o_getw;
static int __fastcall h_geta(void *self, void *edx, uint16_t id, char *buf, uint16_t n)
{
    int r = o_geta(self, edx, id, buf, n);
    dlog("GetTextA %u -> %d ret %p", id, r, _ReturnAddress());
    return r;
}
static void *__fastcall h_getw(void *self, void *edx, void *out, uint16_t id)
{
    void *r = o_getw(self, edx, out, id);
    if (id >= 21300 && id < 21400) dlog("GetTextW %u ret %p", id, _ReturnAddress());
    return r;
}
#endif
void text_init(void)
{
#ifdef SFJP_TEST
    vt_patch((void **)A(0xc162fc), 0, (void *)h_getw, (void **)&o_getw);
    vt_patch((void **)A(0xc16300), 0, (void *)h_geta, (void **)&o_geta);
#endif
    if (!check_bytes(A(A_TEXTCOPY_CALL), "e8 ?? ?? ?? ?? 8b 8d bc fd ff ff") ||
        !check_bytes(A(A_STR_FROMA), "55 8b ec 53 8b 5d 08 56 8b f1 57 33 ff")) {
        dlog("text: unknown exe, not patched");
        return;
    }
    load_translation();
    patch_call(A(A_TEXTCOPY_CALL), (void *)h_textcopy);
    if (check_bytes(A(A_TEXTCOPY_CALL2), "e8 ?? ?? ?? ?? 0f b7 85 c4 fd ff ff"))
        patch_call(A(A_TEXTCOPY_CALL2), (void *)h_textcopy);
    else dlog("text: second loader not found");
    if (check_bytes(A(A_NAME_SITE) - 5, "e8")) g_name_site = A(A_NAME_SITE);
    patch_jmp(A(A_STR_FROMA), (void *)h_str_froma);
    if (check_bytes(A(A_STR_TONARROW), "56 8b f1 ff 76 0c e8 ?? ?? ?? ?? 8b 46 04"))
        patch_jmp(A(A_STR_TONARROW), (void *)h_tonarrow);
    else dlog("text: to_narrow not found");
}
