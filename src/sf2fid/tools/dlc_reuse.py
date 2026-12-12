"""DLC (tag D) strings: reuse FiD's own translations (same dialogue key + English, then same English).
work/units.jsonl (with D) + work/pre_dlc/text_ja.txt + work/pre_dlc/units.jsonl
 -> adds D keys to work/reuse.json, writes work/new_dlc.jsonl (strings never translated)"""
import json, collections, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from reuse import unesc
ROOT = os.path.join(os.path.dirname(__file__), '..')
W = os.path.join(ROOT, 'work')


def main():
    ja = {}
    for l in open(os.path.join(W, 'pre_dlc', 'text_ja.txt'), encoding='utf-8'):
        if l.startswith('#') or '\t' not in l: continue
        r = l.rstrip('\n').split('\t'); ja[r[0]] = unesc(r[2])
    byctx, byen = {}, collections.defaultdict(collections.Counter)
    for l in open(os.path.join(W, 'pre_dlc', 'units.jsonl'), encoding='utf-8'):
        u = json.loads(l)
        if u['k'] not in ja: continue
        byctx[(u['ctx'].get('key'), u['en'])] = ja[u['k']]
        byen[u['en']][ja[u['k']]] += 1
    reuse = json.load(open(os.path.join(W, 'reuse.json'), encoding='utf-8'))
    reuse = {k: v for k, v in reuse.items() if not k.startswith('D')}
    new, n = [], 0
    for l in open(os.path.join(W, 'units.jsonl'), encoding='utf-8'):
        u = json.loads(l)
        if not u['k'].startswith('D'): continue
        en = u['en']; k = (u['ctx'].get('key'), en)
        if k in byctx: reuse[u['k']] = byctx[k]; n += 1
        elif en in byen: reuse[u['k']] = byen[en].most_common(1)[0][0]; n += 1
        else: new.append(u)
    json.dump(reuse, open(os.path.join(W, 'reuse.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    with open(os.path.join(W, 'new_dlc.jsonl'), 'w', encoding='utf-8') as f:
        for u in new: f.write(json.dumps(u, ensure_ascii=False) + '\n')
    ds = set(u['en'] for u in new)
    print('D reused', n, 'new', len(new), 'distinct', len(ds), 'words', sum(len(e.split()) for e in ds),
          collections.Counter(u['ctx']['type'] for u in new))


if __name__ == '__main__':
    main()
