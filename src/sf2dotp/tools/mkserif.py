"""SF2JP/font/sf2jp_serif.ttf: Noto Serif JP (OFL) at weight 500, JIS X 0208 + ASCII,
family renamed "SF2JP Serif" (movie subtitles). usage: python tools/mkserif.py OUTDIR"""
import sys, os
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset

def chars():
    s = set(range(0x20, 0x7f))
    for hi in range(0x81, 0xa0):
        for lo in list(range(0x40, 0x7f)) + list(range(0x80, 0xfd)):
            try: s.add(ord(bytes([hi, lo]).decode('cp932')))
            except UnicodeDecodeError: pass
    for hi in range(0xe0, 0xeb):
        for lo in list(range(0x40, 0x7f)) + list(range(0x80, 0xfd)):
            try: s.add(ord(bytes([hi, lo]).decode('cp932')))
            except UnicodeDecodeError: pass
    return s

out = os.path.join(sys.argv[1], 'SF2JP', 'font')
os.makedirs(out, exist_ok=True)
f = TTFont('C:/Windows/Fonts/NotoSerifJP-VF.ttf')
f = instancer.instantiateVariableFont(f, {'wght': 500})
opt = subset.Options(); opt.name_IDs = ['*']; opt.layout_features = ['*']; opt.notdef_outline = True
sub = subset.Subsetter(opt); sub.populate(unicodes=chars()); sub.subset(f)
for r in f['name'].names:
    if r.nameID in (1, 16): r.string = 'SF2JP Serif'
    elif r.nameID == 4: r.string = 'SF2JP Serif Medium'
    elif r.nameID == 6: r.string = 'SF2JPSerif-Medium'
f.save(os.path.join(out, 'sf2jp_serif.ttf'))
print(os.path.getsize(os.path.join(out, 'sf2jp_serif.ttf')))
