/* Builds SF2JP\cache\{base,addon1,addon2,addon3,dlc}\data\english.cff from the game's own
   english.cff and the translation file SF2JP\text_ja.txt.
   text_ja.txt lines:  KEY<TAB>English<TAB>Japanese   (UTF-8, \n \t \\ escaped)
   (G = dlc\data\GameData.cff: the DLC avatars' names, same string format)
   KEY = B|A|C|D|E (base/addon1/addon2/dlc/addon3) + chunk id (hex) + ':' + offset (hex) of the
   [u32 n][UTF-16 n] string inside the inflated chunk, e.g. B235A:0002E.
   A line is applied only when the game's string at that place equals the
   English column, so a changed game file just leaves those strings English. */
#include "sf2jp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long zinflate(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen);

typedef struct {
    char tag;
    unsigned chunk, off;
    wchar_t *en, *ja;
    int enlen, jalen;
} Entry;

static Entry *g_ent;
static int g_nent, g_loaded;
static CRITICAL_SECTION g_cs;
static int g_done[6];

static int unescape(const char *s, int n, wchar_t **out)
{
    char *t = (char *)malloc(n + 1);
    int i, j = 0, wl;
    for (i = 0; i < n; i++) {
        if (s[i] == '\\' && i + 1 < n) {
            char c = s[++i];
            t[j++] = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
        } else t[j++] = s[i];
    }
    wl = MultiByteToWideChar(CP_UTF8, 0, t, j, NULL, 0);
    *out = (wchar_t *)malloc((wl + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, t, j, *out, wl);
    (*out)[wl] = 0;
    free(t);
    return wl;
}

static int cmp_ent(const void *a, const void *b)
{
    const Entry *x = (const Entry *)a, *y = (const Entry *)b;
    if (x->tag != y->tag) return x->tag - y->tag;
    if (x->chunk != y->chunk) return x->chunk < y->chunk ? -1 : 1;
    return x->off < y->off ? -1 : x->off > y->off;
}

static uint8_t *read_all(const char *path, long *len)
{
    HANDLE h = real_CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD sz, got;
    uint8_t *d;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    sz = GetFileSize(h, NULL);
    d = (uint8_t *)malloc(sz + 1);
    if (!ReadFile(h, d, sz, &got, NULL) || got != sz) { CloseHandle(h); free(d); return NULL; }
    CloseHandle(h);
    d[sz] = 0;
    *len = sz;
    return d;
}

static void load_text(void)
{
    char path[MAX_PATH];
    long len, cap = 0;
    char *d, *p, *end;
    g_loaded = 1;
    _snprintf(path, MAX_PATH, "%stext_ja.txt", g_jpdir);
    d = (char *)read_all(path, &len);
    if (!d) { dlog("cff: no %s", path); return; }
    p = d; end = d + len;
    if (len >= 3 && (uint8_t)p[0] == 0xef && (uint8_t)p[1] == 0xbb && (uint8_t)p[2] == 0xbf) p += 3;
    while (p < end) {
        char *nl = memchr(p, '\n', end - p), *t1, *t2, *le;
        Entry e;
        if (!nl) nl = end;
        le = nl;
        if (le > p && le[-1] == '\r') le--;
        t1 = memchr(p, '\t', le - p);
        t2 = t1 ? memchr(t1 + 1, '\t', le - t1 - 1) : NULL;
        if (*p != '#' && t1 && t2 && t2 + 1 < le && (p[0] == 'B' || p[0] == 'A' || p[0] == 'C' || p[0] == 'D' || p[0] == 'E' || p[0] == 'G') &&
            sscanf(p + 1, "%x:%x", &e.chunk, &e.off) == 2) {
            e.tag = p[0];
            e.enlen = unescape(t1 + 1, (int)(t2 - t1 - 1), &e.en);
            e.jalen = unescape(t2 + 1, (int)(le - t2 - 1), &e.ja);
            if (g_nent == cap) { cap = cap ? cap * 2 : 4096; g_ent = (Entry *)realloc(g_ent, cap * sizeof(Entry)); }
            g_ent[g_nent++] = e;
        }
        p = nl + 1;
    }
    free(d);
    qsort(g_ent, g_nent, sizeof(Entry), cmp_ent);
    dlog("cff: %d text lines", g_nent);
}

typedef struct { uint8_t *p; size_t len, cap; } Buf;
static void put(Buf *b, const void *d, size_t n)
{
    if (b->len + n > b->cap) {
        b->cap = (b->len + n) * 2 + 4096;
        b->p = (uint8_t *)realloc(b->p, b->cap);
    }
    memcpy(b->p + b->len, d, n);
    b->len += n;
}

/* zlib stream with stored (uncompressed) deflate blocks */
static void zstore(Buf *o, const uint8_t *d, size_t n)
{
    uint8_t hdr[2] = {0x78, 0x01};
    put(o, hdr, 2);
    do {
        size_t k = n > 65535 ? 65535 : n;
        uint8_t bh[5];
        bh[0] = (uint8_t)(n == k);
        bh[1] = (uint8_t)k; bh[2] = (uint8_t)(k >> 8);
        bh[3] = (uint8_t)~k; bh[4] = (uint8_t)(~k >> 8);
        put(o, bh, 5);
        put(o, d, k);
        d += k; n -= k;
    } while (n);
}

static uint32_t adler32(const uint8_t *d, size_t n)
{
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n > 5550 ? 5550 : n;
        n -= k;
        while (k--) { a += *d++; b += a; }
        a %= 65521; b %= 65521;
    }
    return b << 16 | a;
}

static void zwrap(Buf *o, const uint8_t *d, size_t n)
{
    uint32_t ad = adler32(d, n);
    uint8_t be[4];
    zstore(o, d, n);
    be[0] = (uint8_t)(ad >> 24); be[1] = (uint8_t)(ad >> 16); be[2] = (uint8_t)(ad >> 8); be[3] = (uint8_t)ad;
    put(o, be, 4);
}

static int newer(const char *a, const char *b) /* a exists and is newer than b (or b missing) */
{
    WIN32_FILE_ATTRIBUTE_DATA fa, fb;
    if (!GetFileAttributesExA(a, GetFileExInfoStandard, &fa)) return 0;
    if (!GetFileAttributesExA(b, GetFileExInfoStandard, &fb)) return 1;
    return CompareFileTime(&fa.ftLastWriteTime, &fb.ftLastWriteTime) > 0;
}

static void mkdirs(const char *path)
{
    char t[MAX_PATH], *s;
    lstrcpynA(t, path, MAX_PATH);
    for (s = t + 3; *s; s++)
        if (*s == '\\') { *s = 0; CreateDirectoryA(t, NULL); *s = '\\'; }
}

static void build(const char *rel, char tag)
{
    char src[MAX_PATH], dst[MAX_PATH], tmp[MAX_PATH], txt[MAX_PATH], dll[MAX_PATH];
    long len;
    uint8_t *d;
    Buf out = {0};
    size_t p;
    int applied = 0, skipped = 0, i0;

    _snprintf(src, MAX_PATH, "%s%s", g_dir, rel);
    _snprintf(dst, MAX_PATH, "%s%s", g_cachedir, rel);
    _snprintf(txt, MAX_PATH, "%stext_ja.txt", g_jpdir);
    GetModuleFileNameA(g_self, dll, MAX_PATH);
    if (newer(dst, src) && newer(dst, txt) && newer(dst, dll)) { dlog("cff: cache ok %s", rel); return; }
    if (!g_loaded) load_text();
    DeleteFileA(dst);
    if (!g_nent) return;
    d = read_all(src, &len);
    if (!d || len < 20) { dlog("cff: cannot read %s", src); free(d); return; }

    for (i0 = 0; i0 < g_nent && g_ent[i0].tag != tag; i0++) ;
    put(&out, d, 20);
    p = 20;
    while (p + 16 <= (size_t)len) {
        uint16_t id = *(uint16_t *)(d + p), a = *(uint16_t *)(d + p + 2), b = *(uint16_t *)(d + p + 4);
        uint32_t clen = *(uint32_t *)(d + p + 6), ulen = *(uint32_t *)(d + p + 12);
        uint16_t c = *(uint16_t *)(d + p + 10);
        const uint8_t *raw = d + p + 16;
        int i = i0, n = 0;
        if (p + 16 + clen > (size_t)len) break;
        while (i < g_nent && g_ent[i].tag == tag && g_ent[i].chunk < id) i++;
        while (i + n < g_nent && g_ent[i + n].tag == tag && g_ent[i + n].chunk == id) n++;
        if (n && (c == 1 || c == 2) && clen) {
            uint8_t *u = (uint8_t *)malloc(ulen + 1);
            long got = zinflate(raw, clen, u, ulen);
            if (got == (long)ulen) {
                Buf nd = {0}, z = {0};
                size_t at = 0;
                int k;
                uint8_t h[16];
                for (k = 0; k < n; k++) {
                    Entry *e = &g_ent[i + k];
                    uint32_t sl;
                    if (e->off < at || e->off + 4 > ulen) { skipped++; continue; }
                    sl = *(uint32_t *)(u + e->off);
                    if (sl != (uint32_t)e->enlen || e->off + 4 + sl * 2 > ulen ||
                        memcmp(u + e->off + 4, e->en, sl * 2)) { skipped++; continue; }
                    put(&nd, u + at, e->off - at);
                    sl = e->jalen;
                    put(&nd, &sl, 4);
                    put(&nd, e->ja, e->jalen * 2);
                    at = e->off + 4 + e->enlen * 2;
                    applied++;
                }
                put(&nd, u + at, ulen - at);
                zwrap(&z, nd.p, nd.len);
                memcpy(h, d + p, 16);
                *(uint32_t *)(h + 6) = (uint32_t)z.len;
                *(uint32_t *)(h + 12) = (uint32_t)nd.len;
                put(&out, h, 16);
                put(&out, z.p, z.len);
                free(nd.p); free(z.p); free(u);
                p += 16 + clen;
                continue;
            }
            dlog("cff: inflate failed chunk %x (%ld)", id, got);
            free(u);
        }
        put(&out, d + p, 16 + clen);
        p += 16 + clen;
        (void)a; (void)b;
    }
    if (p < (size_t)len) put(&out, d + p, len - p);
    free(d);

    mkdirs(dst);
    _snprintf(tmp, MAX_PATH, "%s.tmp", dst);
    {
        HANDLE h = real_CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        DWORD w;
        if (h != INVALID_HANDLE_VALUE) {
            int ok = WriteFile(h, out.p, (DWORD)out.len, &w, NULL) && w == out.len;
            CloseHandle(h);
            if (ok) MoveFileExA(tmp, dst, MOVEFILE_REPLACE_EXISTING);
            else DeleteFileA(tmp);
        }
    }
    free(out.p);
    dlog("cff: built %s applied %d skipped %d", rel, applied, skipped);
}

/* called from the file hooks with a normalized relative path */
void cff_prepare(const char *rel)
{
    int k;
    char tag;
    if (!_stricmp(rel, "base\\data\\english.cff")) k = 0, tag = 'B';
    else if (!_stricmp(rel, "addon1\\data\\english.cff")) k = 1, tag = 'A';
    else if (!_stricmp(rel, "addon2\\data\\english.cff")) k = 2, tag = 'C';
    else if (!_stricmp(rel, "dlc\\data\\english.cff")) k = 3, tag = 'D';
    else if (!_stricmp(rel, "dlc\\data\\GameData.cff")) k = 4, tag = 'G';   /* DLC avatar names */
    else if (!_stricmp(rel, "addon3\\data\\english.cff")) k = 5, tag = 'E';
    else return;
    if (g_done[k]) return;
    EnterCriticalSection(&g_cs);
    if (!g_done[k]) { build(rel, tag); g_done[k] = 1; }
    LeaveCriticalSection(&g_cs);
}

void cff_init(void)
{
    InitializeCriticalSection(&g_cs);
}
