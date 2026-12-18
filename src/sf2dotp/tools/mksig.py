# 検索式フックのパターンを DotP（SpellForce2DemonsofthePast.exe 2.68.5410）の復号後メモリ像から作り、src/sigs.h に書く
#   python tools/mksig.py            （先に python tools/memdump.py で work/dotp_mem.bin を作る）
# exe は SteamStub で .text が暗号化されているので、ファイルではなくメモリ像を使う。再配置表はファイルのものを使う。
# 種類 0: 一致位置+距離がその場所。種類 2: 一致位置+距離にある call（e8 rel32）の行き先
# 伏せる: 再配置表に載る 4 バイト（絶対アドレス）、call/jmp/jcc の rel32
# FiD（Faith in Destiny）の像があれば、そちらでも一意に当たるパターンを選ぶ（同じ系統の版で動きやすくするため）。
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sigtool import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.join(ROOT, '..')
dp = Image(os.path.join(GAME, 'SpellForce2DemonsofthePast.exe'), os.path.join(ROOT, 'work', 'dotp_mem.bin'))
others = []
FID = os.path.join(GAME, '..', 'Spellforce 2 - Faith in Destiny')
if os.path.exists(os.path.join(FID, '_jp', 'work', 'fid_mem.bin')):
    others.append(Image(os.path.join(FID, 'SpellForce2FaithInDestiny.exe'), os.path.join(FID, '_jp', 'work', 'fid_mem.bin')))

# (名前, DotP の位置, 種類, 説明)
SIGS = [
    ('SPLITPATH', 0x9a9aca, 0, 'CRT _splitpath (MBCS)'),
    ('FONTLOAD',  0x467df0, 0, 'CUIFont::Load'),
    ('WRAP',      0x4b9775, 0, 'rich-text tokenizer: mov ax,[ecx]; cmp ax,0x20; ja loop'),
    ('ITEM1',     0x643478, 0, 'item name concat 1: push esi (base)'),
    ('ITEM2',     0x644d8b, 0, 'item name concat 2: push esi (base)'),
    ('TITLE',     0x6db394, 0, 'tooltip title: call fmt_str'),
]

if __name__ == '__main__':
    out = []
    for name, va, kind, note in SIGS:
        r = dp.make(va, others=others) or dp.make(va)
        if not r: raise SystemExit('not unique: %s %08x' % (name, va))
        pat, pre = r
        both = all(len(o.find(pat)) == 1 for o in others)
        out.append((name, pat, pre, kind, va, note, both))
        print('%-10s %08x pre=%2d len=%d fid=%s' % (name, va, pre, len(pat.split()), both))
    lines = ['    { "%s", "%s", %d, %d },   /* DotP %08x %s%s */' % (n, s, pre, k, va, note, '' if b else ' (DotP only)')
             for n, s, pre, k, va, note, b in out]
    hdr = ('/* 検索式フックのパターン（tools/mksig.py が DotP 2.68.5410 の復号後メモリ像から作る。手で直さない）\n'
           '   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離\n'
           '   kind 0: その位置、2: その位置の call の行き先 */\n'
           '#pragma once\n'
           'typedef struct { const char *name, *pat; int off, kind; } Sig;\n'
           'enum { ' + ', '.join('S_' + e[0] for e in SIGS) + ', S_COUNT };\n'
           '#ifdef SF2JP_SIGS_TABLE\n'
           'static const Sig g_sigs[S_COUNT] = {\n' + '\n'.join(lines) + '\n};\n'
           '#endif\n')
    d = os.path.join(ROOT, 'src')
    if not os.path.isdir(d): d = os.path.dirname(os.path.abspath(__file__))
    open(os.path.join(d, 'sigs.h'), 'w', encoding='utf-8', newline='\r\n').write(hdr)
    print(os.path.join(d, 'sigs.h'))
