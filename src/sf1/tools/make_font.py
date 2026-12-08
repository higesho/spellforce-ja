# Noto Serif JP (SIL OFL 1.1) -> SemiBold static instance, subset to every JIS X 0208 character
# (so edited translations still show) -> build/sfjp_font.ttf, embedded in the DLL as resource SFJP/1
import os, sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
SRC = r'C:\Windows\Fonts\NotoSerifJP-VF.ttf'
WEIGHT = int(sys.argv[1]) if len(sys.argv) > 1 else 600

chars = set()
for b1 in range(0xa1, 0xff):
    for b2 in range(0xa1, 0xff):
        try:
            chars.add(bytes([b1, b2]).decode('euc_jp'))
        except UnicodeDecodeError:
            pass
chars.update(chr(c) for c in range(0x20, 0x7f))
chars.update('～〜−‐―…‥・')
print('chars', len(chars))
f = TTFont(SRC)
f = instancer.instantiateVariableFont(f, {'wght': WEIGHT})
opt = subset.Options()
opt.name_IDs = ['*']; opt.name_languages = ['*']; opt.notdef_outline = True; opt.hinting = False
opt.layout_features = ['palt']; opt.drop_tables += ['DSIG']
s = subset.Subsetter(opt)
s.populate(unicodes=[ord(c) for c in chars])
s.subset(f)
for rec in f['name'].names:          # unique name: never clashes with an installed Noto Serif JP
    if rec.nameID in (1, 4, 16):
        rec.string = 'SFJP Serif'
    elif rec.nameID == 6:
        rec.string = 'SFJPSerif'
out = os.path.join(ROOT, 'build', 'sfjp_font.ttf')
f.save(out)
print(out, os.path.getsize(out), 'bytes')
