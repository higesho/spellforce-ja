"""Make translation chunks: python tools/chunks.py  -> text/chunks/*.json, text/units.json

units.json : {rep_key: {"en", "type", "keys": [all cff keys with this text], "spk", "key"}}
names  n000.. : short names / labels (deduplicated per type)
texts  c000.. : dialogue and quests in game order, other sentences deduplicated per type
Each chunk: {"name", "kind", "terms": [[en, ja, note]...], "items": [{"k", "en", "type", "spk", "key"}]}
"""
import json, os, re, sys

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
NAMES_PER = 400
TEXT_CHARS = 8000
ORDERED = ('dialogue', 'quest')


def load_glossary():
    g = []
    p = R + '/text/glossary.tsv'
    if not os.path.exists(p):
        return g
    for line in open(p, encoding='utf-8'):
        line = line.rstrip('\n')
        if not line or line.startswith('#'):
            continue
        f = line.split('\t')
        if len(f) < 2 or not f[0].strip() or not f[1].strip():
            continue
        en = f[0].strip()
        rx = re.compile(r'(?<![A-Za-z])' + re.escape(en) + r"(?![a-z])", re.I if (' ' in en or not en[:1].isupper()) else 0)
        g.append((en, f[1].strip(), f[2].strip() if len(f) > 2 else '', rx))
    return g


def terms_for(items, gl):
    text = '\n'.join(it['en'] for it in items)
    out = []
    for en, ja, note, rx in gl:
        if rx.search(text):
            out.append([en, ja, note] if note else [en, ja])
    return out


def is_name(u):
    s = re.sub(r'<[^>]*>', '', u['en']).strip()
    return len(s) <= 45 and not re.search(r'[.!?:]$', s) and s.count(' ') <= 6


def main():
    us = [json.loads(l) for l in open(R + '/work/' + (sys.argv[1] if len(sys.argv) > 1 else 'units.jsonl'), encoding='utf-8')]
    units, seen = {}, {}
    names, texts = [], []
    for u in us:
        t = u['ctx']['type']
        if t not in ORDERED:
            dk = (t, u['en'])
            if dk in seen:
                units[seen[dk]]['keys'].append(u['k'])
                continue
            seen[dk] = u['k']
        units[u['k']] = {'en': u['en'], 'type': t, 'keys': [u['k']]}
        it = {'k': u['k'], 'en': u['en'], 'type': t}
        for f in ('spk', 'key'):
            if u['ctx'].get(f):
                it[f] = u['ctx'][f]
                units[u['k']][f] = u['ctx'][f]
        (texts if t in ORDERED or not is_name(u) else names).append(it)
    pre = sys.argv[2] if len(sys.argv) > 2 else ''   # prefix for an extra set (e.g. 'd' for the DLC): text/units_d.json, chunks dn000/dc000
    json.dump(units, open(R + '/text/units%s.json' % ('_' + pre if pre else ''), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    gl = load_glossary()
    os.makedirs(R + '/text/chunks', exist_ok=True)
    chunks = []
    for i in range(0, len(names), NAMES_PER):
        chunks.append((pre + 'n%03d' % (i // NAMES_PER), 'names', names[i:i + NAMES_PER]))
    cur, size, n, prevconv = [], 0, 0, None
    for it in texts:
        conv = re.sub(r'_\d+(PC)?$|_T\d+.*$', '', it.get('key', it['type']))
        if size >= TEXT_CHARS * 0.8 and conv != prevconv or size >= TEXT_CHARS * 1.3:
            chunks.append((pre + 'c%03d' % n, 'texts', cur))
            n += 1
            cur, size = [], 0
        cur.append(it)
        size += len(it['en'])
        prevconv = conv
    if cur:
        chunks.append((pre + 'c%03d' % n, 'texts', cur))
    for f in os.listdir(R + '/text/chunks'):
        if (f.startswith(pre) if pre else not f[0].isalpha() or f[0] in 'nc'):
            os.remove(R + '/text/chunks/' + f)
    for name, kind, items in chunks:
        json.dump({'name': name, 'kind': kind, 'terms': terms_for(items, gl), 'items': items},
                  open(R + '/text/chunks/%s.json' % name, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print(len(units), 'units;', len(chunks), 'chunks;', sum(1 for c in chunks if c[1] == 'names'), 'name chunks')


if __name__ == '__main__':
    main()
