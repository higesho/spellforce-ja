"""text/out/*.json (one key per distinct line) -> every key (text/units.json) -> work/trans.json -> OUT text_ja.txt
usage: python -X utf8 tools/merge.py OUT.txt"""
import sys, os, re, json, glob
sys.path.insert(0, os.path.dirname(__file__))
import mktext

ROOT = os.path.join(os.path.dirname(__file__), '..')

def load():
    out = {}
    for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'out', '*.json'))):
        out.update(json.load(open(f, encoding='utf-8')))
    units = {}
    for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'units*.json'))):   # units.json + units_d.json (DLC)
        units.update(json.load(open(f, encoding='utf-8')))
    trans, miss = dict(json.load(open(os.path.join(ROOT, 'work', 'reuse.json'), encoding='utf-8'))), 0   # FiD: SF2 translations first
    for rep, u in units.items():
        ja = out.get(rep)
        if ja is None:
            miss += 1
            continue
        for k in u['keys']:
            trans[k] = ja
    for k, v in out.items():   # G: DLC avatar names (GameData.cff), not in units*.json
        if k[0] == 'G':
            trans[k] = v
    pf = os.path.join(ROOT, 'text', 'postfix.tsv')   # whole-text replacements after review: old<TAB>new
    if os.path.exists(pf):
        rules = []
        for l in open(pf, encoding='utf-8'):
            r = l.rstrip('\n').split('\t')
            if l.startswith('#') or len(r) < 2 or not r[0]:
                continue
            if re.fullmatch(r'[ァ-ヴー・]+', r[0]):
                rules.append((re.compile(r'(?<![ァ-ヴー])' + re.escape(r[0]) + r'(?![ァ-ヴー])'), r[1]))
            else:
                rules.append((re.compile(re.escape(r[0])), r[1]))
        for k, v in trans.items():
            for p, s in rules:
                v = p.sub(lambda m: s, v)
            trans[k] = v
    # 「…」 around a whole line whose English has no quotes
    ens = {}
    for l in open(os.path.join(ROOT, 'work', 'units.jsonl'), encoding='utf-8'):
        u = json.loads(l); ens[u['k']] = u['en']
    for k, v in trans.items():
        m = re.match(r'^((?:<[^>]+>\s*)*)「([^「」]*)」(\s*)$', v)
        if m and not re.search('["“”]', ens.get(k, '')):
            trans[k] = m.group(1) + m.group(2) + m.group(3)
    ff = os.path.join(ROOT, 'text', 'fixes.tsv')   # per-key fixes: key<TAB>old<TAB>new (new empty with old "*" = replace whole line)
    if os.path.exists(ff):
        for l in open(ff, encoding='utf-8'):
            r = l.rstrip('\n').split('\t')
            if l.startswith('#') or len(r) < 3 or r[0] not in trans:
                continue
            if r[1] == '*':
                trans[r[0]] = r[2]
            elif r[1] in trans[r[0]]:
                trans[r[0]] = trans[r[0]].replace(r[1], r[2])
            else:
                print('fixes.tsv: not found', r[0], r[1])
    return trans, miss

if __name__ == '__main__':
    trans, miss = load()
    json.dump(trans, open(os.path.join(ROOT, 'work', 'trans.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    print(len(trans), 'keys,', miss, 'distinct lines untranslated')
    print(mktext.write(trans, sys.argv[1]), 'lines written')
