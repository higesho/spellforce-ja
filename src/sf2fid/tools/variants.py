"""Find katakana spellings that differ from the glossary for proper nouns.
For each glossary term, look at lines whose English has the term but whose translation lacks the glossary
spelling; collect katakana words there that look like the glossary spelling.
-> work/variants.tsv : en  glossary  variant  count  example"""
import json, re, os, collections, difflib
ROOT = os.path.join(os.path.dirname(__file__), '..')
tr = json.load(open(os.path.join(ROOT, 'work', 'trans.json'), encoding='utf-8'))
units = [json.loads(l) for l in open(os.path.join(ROOT, 'work', 'units.jsonl'), encoding='utf-8')]
gl = [l.rstrip('\n').split('\t') for l in open(os.path.join(ROOT, 'text', 'glossary.tsv'), encoding='utf-8') if '\t' in l]
KATA = re.compile(r'[ァ-ヴー・゠]{2,}')
seen = set(); out = []
for row in gl:
    e, j = row[0], row[1]
    ks = KATA.findall(j)
    if not ks or not re.match(r"^[A-Z][A-Za-z'’ -]+$", e) or e in seen:
        continue
    seen.add(e)
    pat = re.compile(r'\b' + re.escape(e) + r'\b')
    cand = collections.Counter(); ex = {}
    for u in units:
        ja = tr.get(u['k'])
        if not ja or not pat.search(u['en']):
            continue
        for k in ks:
            if k in ja:
                continue
            for w in KATA.findall(ja):
                for part in {w} | set(w.split('・')):
                    if part != k and len(part) >= 2 and difflib.SequenceMatcher(None, part, k).ratio() >= 0.6:
                        cand[(k, part)] += 1; ex.setdefault((k, part), ja[:50])
    for (k, v), n in cand.items():
        out.append((e, k, v, n, ex[(k, v)]))
out.sort(key=lambda x: -x[3])
with open(os.path.join(ROOT, 'work', 'variants.tsv'), 'w', encoding='utf-8') as f:
    for r in out:
        f.write('\t'.join(map(str, r)) + '\n')
print(len(out))
