/* Extra glyphs for the game's .dft fonts.
   CUIFont::Load (0x48b3b0, thiscall(stream)) reads the .dft sequentially via
   stream->vt[1](buf, n). We read the whole font from the real stream, append an
   extra texture page and glyph records from SF2JP\font\cerigo_NN.add, and hand
   the result to the original loader through a memory stream.
   .add record: u32 code, 9 floats, u32 override flag, u32 channel mask. */
#include "sf2jp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { void **vt; } Stream;
typedef void (__fastcall *ReadFn)(Stream *s, void *edx, void *buf, unsigned n);

typedef struct {
    void **vt;
    uint8_t *buf;
    unsigned pos, len;
} MemStream;

static void __fastcall mem_read(MemStream *s, void *edx, void *buf, unsigned n)
{
    unsigned k = n;
    if (s->pos + k > s->len) k = s->len > s->pos ? s->len - s->pos : 0;
    memcpy(buf, s->buf + s->pos, k);
    if (k < n) memset((uint8_t *)buf + k, 0, n - k);
    s->pos += n;
}
static void __fastcall mem_other(MemStream *s, void *edx)
{
    dlog("fonts: unexpected stream call");
}
static void *g_memvt[16];

static void (__fastcall *o_load)(void *font, void *edx, Stream *st);
static uint8_t g_tramp[16];

typedef struct { uint8_t *p; unsigned len, cap; } Buf;
static void put(Buf *b, const void *d, unsigned n)
{
    if (b->len + n > b->cap) {
        b->cap = (b->len + n) * 2 + 1024;
        b->p = (uint8_t *)realloc(b->p, b->cap);
    }
    memcpy(b->p + b->len, d, n);
    b->len += n;
}

static int rd(Stream *st, Buf *b, unsigned n)
{
    uint8_t tmp[4096];
    while (n) {
        unsigned k = n > sizeof tmp ? sizeof tmp : n;
        ((ReadFn)st->vt[1])(st, NULL, tmp, k);
        put(b, tmp, k);
        n -= k;
    }
    return 1;
}

static uint8_t *load_add(int size, unsigned *len)
{
    char path[MAX_PATH];
    FILE *f;
    uint8_t *d;
    long n;
    sprintf(path, "%sfont\\cerigo_%d.add", g_jpdir, size);
    f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    d = (uint8_t *)malloc(n);
    if (fread(d, 1, n, f) != (size_t)n || n < 12 || memcmp(d, "SF2A", 4)) { fclose(f); free(d); return NULL; }
    fclose(f);
    *len = (unsigned)n;
    return d;
}

#pragma pack(push, 1)
typedef struct { uint16_t n, ntex, first, last; float f1, size; } Hdr;
#pragma pack(pop)

static void __fastcall font_load(void *font, void *edx, Stream *st)
{
    Buf src = {0}, out = {0};
    Hdr h, nh;
    unsigned i, o, addlen = 0, nadd, namelen, mapn, nmapn, newlast;
    uint8_t *add;
    uint16_t *map;
    MemStream ms;

    rd(st, &src, sizeof h);
    memcpy(&h, src.p, sizeof h);
    for (i = 0; i < h.ntex; i++) {
        uint32_t l;
        rd(st, &src, 4);
        memcpy(&l, src.p + src.len - 4, 4);
        rd(st, &src, l);
    }
    mapn = h.last - h.first + 1;
    rd(st, &src, mapn * 2);
    rd(st, &src, h.n * 44);
    dlog("fonts: load size %.0f n %u ntex %u first %x last %x", h.size, h.n, h.ntex, h.first, h.last);

    add = load_add((int)(h.size + 0.5f), &addlen);
    if (!add) {
        dlog("fonts: no add file");
        out = src;
    } else {
        unsigned nnew = 0;
        uint32_t *recs;
        memcpy(&nadd, add + 4, 4);
        memcpy(&namelen, add + 8, 4);
        recs = (uint32_t *)(add + 12 + namelen);
        newlast = h.last;
        for (i = 0; i < nadd; i++) if (recs[i * 12] > newlast && recs[i * 12] <= 0xffff) newlast = recs[i * 12];
        nmapn = newlast - h.first + 1;
        map = (uint16_t *)malloc(nmapn * 2);
        memset(map, 0xff, nmapn * 2);
        /* offset of old map within src */
        o = sizeof h;
        for (i = 0; i < h.ntex; i++) { uint32_t l; memcpy(&l, src.p + o, 4); o += 4 + l; }
        memcpy(map, src.p + o, mapn * 2);
        for (i = 0; i < nadd; i++) {
            uint32_t c = recs[i * 12];
            if (c < h.first || c > newlast || (map[c - h.first] != 0xffff && !recs[i * 12 + 10])) continue;
            if (h.n + nnew >= 0xffff) break;
            map[c - h.first] = (uint16_t)(h.n + nnew);
            nnew++;
        }
        nh = h;
        nh.n = (uint16_t)(h.n + nnew);
        nh.ntex = h.ntex + 1;
        nh.last = (uint16_t)newlast;
        put(&out, &nh, sizeof nh);
        put(&out, src.p + sizeof h, o - sizeof h);          /* old texture names */
        put(&out, &namelen, 4);
        put(&out, add + 12, namelen);
        put(&out, map, nmapn * 2);
        put(&out, src.p + o + mapn * 2, h.n * 44);          /* old glyphs */
        for (i = 0; i < nadd; i++) {
            uint32_t *r = recs + i * 12, c = r[0], tex = h.ntex;
            if (c < h.first || c > newlast) continue;
            if (map[c - h.first] < h.n) continue;            /* game already had it */
            put(&out, r + 1, 36);
            put(&out, &tex, 4);
            put(&out, r + 11, 4);
        }
        dlog("fonts: added %u glyphs, last %x", nnew, newlast);
        free(map);
        free(add);
        free(src.p);
    }
    ms.vt = g_memvt;
    ms.buf = out.p;
    ms.pos = 0;
    ms.len = out.len;
    o_load(font, NULL, (Stream *)&ms);
    if (ms.pos != ms.len) dlog("fonts: loader read %u of %u", ms.pos, ms.len);
    free(out.p);
}

void fonts_init(void)
{
    DWORD p;
    int i;
    uintptr_t a = g_addr[S_FONTLOAD];
    if (!a || !check_bytes(a, "6a ff 68 ?? ?? ?? ?? 64 a1")) { dlog("fonts: bytes differ"); return; }
    for (i = 0; i < 16; i++) g_memvt[i] = (void *)mem_other;
    g_memvt[1] = (void *)mem_read;
    memcpy(g_tramp, (void *)a, 7);
    g_tramp[7] = 0xe9;
    *(int32_t *)(g_tramp + 8) = (int32_t)(a + 7 - ((uintptr_t)g_tramp + 12));
    VirtualProtect(g_tramp, sizeof g_tramp, PAGE_EXECUTE_READWRITE, &p);
    o_load = (void (__fastcall *)(void *, void *, Stream *))(void *)g_tramp;
    patch_jmp(a, (void *)font_load);
    dlog("fonts: hooked");
}
