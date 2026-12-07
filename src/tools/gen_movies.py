# text/movies.json -> dist/SpellForceJP/movies_ja.txt (read by the DLL at start: "== name" / "t0<TAB>t1<TAB>text", \n = line break)
#   python -X utf8 tools/gen_movies.py
# Lines too wide for the 720-pixel movie are broken in two at punctuation / after a particle near the middle.
import os, json
from PIL import ImageFont
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
FONT = os.path.join(ROOT, 'build', 'sfjp_font.ttf')
W_MOVIE, FS = 720, 26          # moviesub.c: fs = h*26/576, text width (w*q) - 4*(fs/3), q >= 1 on wide screens
PUNCT = set('、。！？」）…')
PART = set('はがをにでとのへもや')
KANA = lambda c: 'ぁ' <= c <= 'ゟ'
KATA = lambda c: 'ァ' <= c <= 'ヺ' or c == 'ー' or c == '・'
KANJI = lambda c: '一' <= c <= '鿿' or c in '々〆'


def wrap(f, s):
    avail = W_MOVIE - 4 * (FS // 3) - 8
    W = f.getlength
    tot = W(s)
    if tot <= avail:
        return s
    best = None
    for i in range(1, len(s)):
        a, b = s[:i], s[i:]
        if W(a) > avail or W(b) > avail: continue
        if b[0] in PUNCT or b[0] == 'ー': continue
        x, y = a[-1], b[0]
        if x in PUNCT: pen = 0
        elif x in PART and not KANA(y): pen = 0.4
        elif KATA(x) and KATA(y): pen = 1.0
        elif x.isascii() and y.isascii(): pen = 1.0
        elif x.isdigit() and KANJI(y): pen = 1.0
        elif KANA(y) and not KANA(x): pen = 0.6
        elif KANA(x) and KANA(y): pen = 0.5
        elif KANJI(x) and KANJI(y): pen = 0.5
        else: pen = 0.25
        sc = abs(W(a) - W(b)) / tot + pen
        if best is None or sc < best[0]: best = (sc, i)
    if not best:
        raise SystemExit('3+ lines: ' + s)
    return s[:best[1]] + chr(92) + 'n' + s[best[1]:]


def main():
    f = ImageFont.truetype(FONT, FS)
    mv = json.load(open(os.path.join(ROOT, 'text', 'movies.json'), encoding='utf-8'))['movies']
    out = ['# スペルフォース 日本語化パッチ: ムービーの字幕（videos' + chr(92) + '<名前>.bik）',
           '# 「開始ミリ秒<TAB>終了ミリ秒<TAB>字幕」。' + chr(92) + 'n で改行。書き換えたらゲームを起動し直してください。']
    n = 0
    for m in mv:
        out.append('== ' + m['name'])
        for t0, t1, ja, en in m['subs']:
            out.append('%d\t%d\t%s' % (t0, t1, wrap(f, ja)))
            n += 1
    p = os.path.join(ROOT, 'dist', 'SpellForceJP', 'movies_ja.txt')
    open(p, 'w', encoding='utf-8-sig', newline='\r\n').write('\n'.join(out) + '\n')
    print(len(mv), 'movies', n, 'subs ->', p)


if __name__ == '__main__':
    main()
