"""Extra glyphs for the Cerigo fonts (punctuation, fullwidth forms, symbols the
game font lacks), rendered from Noto Serif JP (OFL).
Writes  out/SF2JP/font/cerigo_NN.add               (glyph records for the DLL)
        out/SF2JP/data/base/gfx/common/sf2jp_cerigo_NN.dds  (512x512 A8R8G8B8 page)
usage: python tools/mkfont.py OUTDIR [weight]"""
import sys, os, struct
from PIL import Image, ImageFont, ImageDraw
sys.path.insert(0, os.path.dirname(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'work'))
import dft

FONT = 'C:/Windows/Fonts/NotoSerifJP-VF.ttf'
PAGE = 512
SHIFT = 0.07   # game CJK glyphs sit ~0.07 em higher than Noto's ideographic box
SIZES = (18, 24, 30)
OVERRIDE = (0x2026, 0x2025, 0x2015)   # replace the game's Latin-style forms


def candidates():
    s = set()
    for hi in range(0x81, 0x85):            # JIS rows 1-8 (symbols, kana, greek, cyrillic, box)
        for lo in list(range(0x40, 0x7f)) + list(range(0x80, 0xfd)):
            try:
                s.add(ord(bytes([hi, lo]).decode('cp932')))
            except UnicodeDecodeError:
                pass
    s.update(range(0xff01, 0xff5f))
    s.update([0x2026, 0x2025, 0x2015, 0x2014, 0x301c, 0xff5e, 0x3000])
    return sorted(c for c in s if c > 0x7f)


def missing(size):
    have = None
    for p, name, d in dft.fonts():
        if name.lower().endswith('cerigo_%d.dft' % size):
            f = dft.parse(d)
            h = {f['first'] + i for i, v in enumerate(f['map']) if v != 0xffff}
            have = h if have is None else have & h
    return [c for c in candidates() if c not in have or c in OVERRIDE]


def build(out, weight):
    os.makedirs(os.path.join(out, 'SF2JP', 'font'), exist_ok=True)
    os.makedirs(os.path.join(out, 'SF2JP', 'data', 'base', 'gfx', 'common'), exist_ok=True)
    for S in SIZES:
        font = ImageFont.truetype(FONT, S)
        font.set_variation_by_axes([weight])
        pages = [Image.new('L', (PAGE, PAGE), 0) for i in range(4)]
        ch_i = 0
        x = y = 1
        rowh = 0
        recs = []
        for c in missing(S):
            ch = chr(c)
            if c == 0x3000:
                l = t = r = b = 0
            else:
                l, t, r, b = font.getbbox(ch, anchor='ls')
            adv = font.getlength(ch)
            if r <= l or b <= t:      # blank (ideographic space)
                recs.append((c, (0, 0, 0, 0, 0, 0, adv / S, 0, 0), 0))
                continue
            w, h = r - l + 2, b - t + 2
            if x + w + 1 > PAGE:
                x, y, rowh = 1, y + rowh + 1, 0
            if y + h + 1 > PAGE:
                ch_i += 1
                x, y, rowh = 1, 1, 0
                if ch_i == 4:
                    raise SystemExit('page full at size %d' % S)
            g = Image.new('L', (w, h), 0)
            ImageDraw.Draw(g).text((1 - l, 1 - t), ch, font=font, fill=255, anchor='ls')
            pages[ch_i].paste(g, (x, y))
            f4 = (l - 1) / S
            f5 = w / S
            f6 = adv / S - f4 - f5
            f7 = h / S
            f8 = (t - 1) / S - SHIFT
            recs.append((c, (x / PAGE, y / PAGE, (x + w) / PAGE, (y + h) / PAGE, f4, f5, f6, f7, f8), 0xff << (8 * ch_i)))
            x += w + 1
            rowh = max(rowh, h)
        name = 'sf2jp_cerigo_%d' % S
        with open(os.path.join(out, 'SF2JP', 'font', 'cerigo_%d.add' % S), 'wb') as fp:
            nb = name.encode()
            fp.write(b'SF2A' + struct.pack('<II', len(recs), len(nb)) + nb)
            for c, g, mask in recs:
                fp.write(struct.pack('<I9fII', c, *g, 1 if c in OVERRIDE else 0, mask))
        hdr = bytearray(128)
        struct.pack_into('<4sIIIIII', hdr, 0, b'DDS ', 124, 0x100f, PAGE, PAGE, PAGE * 4, 0)
        struct.pack_into('<II4sIIIII', hdr, 76, 32, 0x41, b'\0\0\0\0', 32, 0xff0000, 0xff00, 0xff, 0xff000000)
        struct.pack_into('<I', hdr, 108, 0x1000)
        body = bytearray(PAGE * PAGE * 4)
        for i in range(4):
            body[i::4] = pages[i].tobytes()
        with open(os.path.join(out, 'SF2JP', 'data', 'base', 'gfx', 'common', name + '.dds'), 'wb') as fp:
            fp.write(bytes(hdr) + bytes(body))
        print(S, len(recs), 'glyphs, channel %d to y=%d' % (ch_i, y + rowh))


if __name__ == '__main__':
    build(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 400)
