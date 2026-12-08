# words.json -> work/movie/units.json {name: [[t0_ms, t1_ms, en], ...]} (sentence-sized subtitle units)
import os, json, re
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
W = json.load(open(os.path.join(ROOT, 'work', 'movie', 'words.json'), encoding='utf-8'))
# hand fixes: word index -> replacement ('' drops the word: ASR repeats/orphans); punctuation for unpunctuated runs
FIX = {
    'intro': {82: ' downfall.', 85: ' win.', 90: ' lie.', 91: ' It', 97: '', 107: ' about', 108: '', 109: ''},
    'extro': {0: ''},
    'extro3': {3: '', 4: ' It is'},
    'intro2': {24: ' Aryn'},
    'intro3': {6: ' Ereon.'},
}
W.pop('extro2', None)
for k in [k for k, v in W.items() if not v]: W.pop(k)
for k, fx in FIX.items():
    ws = W[k]
    for i, t in fx.items():
        ws[i] = ws[i][:2] + [t]
    W[k] = [w for w in ws if w[2]]


def split(cur):
    dur = cur[-1][1] - cur[0][0]
    n = len(''.join(x[2] for x in cur))
    if (dur <= 6.5 and n <= 90) or len(cur) < 4:
        return [cur]
    best, bi = None, 0
    for i in range(2, len(cur) - 1):
        left = len(''.join(x[2] for x in cur[:i]))
        score = abs(left - n / 2) / n
        t = cur[i - 1][2].strip()
        if t.endswith((',', ';', ':', '--')): score -= 0.25
        elif cur[i][2].strip().lower() in ('and', 'but', 'while', 'which', 'that', 'as', 'for', 'with', 'where', 'when', 'to'): score -= 0.08
        if best is None or score < best: best, bi = score, i
    return split(cur[:bi]) + split(cur[bi:])


def units(words):
    sents, cur = [], []
    for w in words:
        if cur and (w[0] - cur[-1][1] > 0.8):
            sents.append(cur); cur = []
        cur.append(w)
        t = w[2].strip()
        if re.search(r'[.?!]["\x27]?$', t):
            sents.append(cur); cur = []
    if cur: sents.append(cur)
    out = []
    for c in sents:
        for p in split(c):
            out.append([p[0][0], p[-1][1], ''.join(x[2] for x in p).strip()])
    res = []
    for i, (a, b, s) in enumerate(out):
        nxt = out[i + 1][0] if i + 1 < len(out) else b + 2
        b2 = min(max(b + 0.4, a + 1.5), nxt - 0.05)
        res.append([int(a * 1000), int(max(b2, b) * 1000), s])
    return res


R = {k: units(v) for k, v in W.items()}
json.dump(R, open(os.path.join(ROOT, 'work', 'movie', 'units.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
with open(os.path.join(ROOT, 'work', 'movie', 'units.txt'), 'w', encoding='utf-8') as f:
    for k, v in R.items():
        f.write('== %s %d\n' % (k, len(v)))
        for i, (a, b, s) in enumerate(v):
            f.write('%s.%d %d-%d %s\n' % (k, i, a, b, s))
print(sum(len(v) for v in R.values()))
