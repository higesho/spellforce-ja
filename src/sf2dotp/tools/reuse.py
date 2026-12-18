"""Reuse SpellForce 2 (Anniversary Edition) translations for FiD strings.
work/units.jsonl (FiD) + SF2 release text_ja.txt + SF2 work/units.jsonl
 -> work/reuse.json {FiD key: ja}, work/new_units.jsonl (strings SF2 never had)"""
import json, collections, os
ROOT = os.path.join(os.path.dirname(__file__), '..')
SF2 = os.path.join(ROOT, '..', '..', 'Spellforce 2 - Faith in Destiny', '_jp')
BS = chr(92)


def unesc(s):
    out, i = [], 0
    while i < len(s):
        if s[i] == BS and i + 1 < len(s):
            c = s[i + 1]; out.append({'n': '\n', 't': '\t', 'r': '\r'}.get(c, c)); i += 2
        else:
            out.append(s[i]); i += 1
    return ''.join(out)


def main():
    ja = {}
    for l in open(os.path.join(SF2, 'release', 'SF2JP', 'text_ja.txt'), encoding='utf-8'):
        if l.startswith('#') or '\t' not in l: continue
        r = l.rstrip('\n').split('\t'); ja[r[0]] = unesc(r[2])
    byctx, byen = {}, collections.defaultdict(collections.Counter)
    for l in open(os.path.join(SF2, 'work', 'units.jsonl'), encoding='utf-8'):
        u = json.loads(l)
        if u['k'] not in ja: continue
        byctx[(u['ctx'].get('key'), u['en'])] = ja[u['k']]
        byen[u['en']][ja[u['k']]] += 1
    reuse, new, amb = {}, [], 0
    for l in open(os.path.join(ROOT, 'work', 'units.jsonl'), encoding='utf-8'):
        u = json.loads(l); en = u['en']; k = (u['ctx'].get('key'), en)
        if k in byctx: reuse[u['k']] = byctx[k]
        elif en in byen:
            reuse[u['k']] = byen[en].most_common(1)[0][0]; amb += len(byen[en]) > 1
        else: new.append(u)
    json.dump(reuse, open(os.path.join(ROOT, 'work', 'reuse.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    with open(os.path.join(ROOT, 'work', 'new_units.jsonl'), 'w', encoding='utf-8') as f:
        for u in new: f.write(json.dumps(u, ensure_ascii=False) + '\n')
    c = collections.Counter(u['k'][0] for u in new)
    ds = set(u['en'] for u in new)
    print('reuse', len(reuse), 'fallback-with-variants', amb, 'new', len(new), dict(c), 'distinct', len(ds), 'words', sum(len(e.split()) for e in ds))


if __name__ == '__main__':
    main()
