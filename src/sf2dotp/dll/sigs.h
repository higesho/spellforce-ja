/* 検索式フックのパターン（tools/mksig.py が DotP 2.68.5410 の復号後メモリ像から作る。手で直さない）
   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離
   kind 0: その位置、2: その位置の call の行き先 */
#pragma once
typedef struct { const char *name, *pat; int off, kind; } Sig;
enum { S_SPLITPATH, S_FONTLOAD, S_WRAP, S_ITEM1, S_ITEM2, S_TITLE, S_COUNT };
#ifdef SF2JP_SIGS_TABLE
static const Sig g_sigs[S_COUNT] = {
    { "SPLITPATH", "55 8b ec 51 51 83 65 fc 00 53 8b 5d", 0, 0 },   /* DotP 009a9aca CRT _splitpath (MBCS) */
    { "FONTLOAD", "5e 0c 5e 5b 64 89 0d 00 00 00 00 83 c4 10 c3 cc 6a ff 68 ?? ?? ?? ?? 64 a1 00 00 00", 16, 0 },   /* DotP 00467df0 CUIFont::Load */
    { "WRAP", "66 8b 01 66 3d 20 00 77 a9 5f 5d 5b", 0, 0 },   /* DotP 004b9775 rich-text tokenizer: mov ax,[ecx]; cmp ax,0x20; ja loop */
    { "ITEM1", "56 50 8d 54 24 64 52 c6 84 24 8c 02", 0, 0 },   /* DotP 00643478 item name concat 1: push esi (base) */
    { "ITEM2", "56 50 8d 94 24 98 01 00 00 52 c6 84", 0, 0 },   /* DotP 00644d8b item name concat 2: push esi (base) */
    { "TITLE", "8d 94 24 d4 03 00 00 52 e8 ?? ?? ?? ?? 83 c4 20 6a ff 53 50", 8, 0 },   /* DotP 006db394 tooltip title: call fmt_str */
};
#endif
