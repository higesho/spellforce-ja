"""DotP 対訳チェックのジョブを作る: python -X utf8 tools/review_jobs.py -> work/review/jobNN.txt
本文は units.json の順（会話の順）。同じ原文・同じ訳は 1 回だけ。"""
import json, os, re, glob
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PER = 250


def main():
    out = {}
    for f in sorted(glob.glob(R + '/text/out/[cn]*.json')):
        out.update(json.load(open(f, encoding='utf-8')))
    units = json.load(open(R + '/text/units.json', encoding='utf-8'))
    gl = []
    for l in open(R + '/text/glossary.tsv', encoding='utf-8'):
        r = l.rstrip('\n').split('\t')
        if l.startswith('#') or len(r) < 2 or not r[0].strip():
            continue
        gl.append((r[0].strip(), r[1].strip(), re.compile(r'(?<![A-Za-z])' + re.escape(r[0].strip()) + r"(?![a-z])")))
    tone = open(R + '/text/tone.md', encoding='utf-8').read()
    tone = tone[tone.index('## 1.'):tone.index('## 2.')] + tone[tone.index('## 6.'):]
    items, seen = [], set()
    for k, u in units.items():
        ja = out.get(k)
        if ja is None or (u['en'], ja) in seen:
            continue
        seen.add((u['en'], ja))
        items.append((k, u, ja))
    os.makedirs(R + '/work/review', exist_ok=True)
    n = 0
    for i in range(0, len(items), PER):
        part = items[i:i + PER]
        text = '\n'.join(u['en'] for _, u, _ in part)
        terms = [(e, j) for e, j, rx in gl if rx.search(text)]
        lines = ['# 口調表（主人公と DotP）', tone, '', '# この範囲の用語（英語 → 決まった訳）']
        lines += ['%s → %s' % t for t in terms]
        lines += ['', '# 本文（@鍵 [種類] 〔話者／会話キー〕）', '']
        for k, u, ja in part:
            who = u.get('spk', '') + ('／' + u['key'] if u.get('key') else '')
            lines.append('@%s [%s] 〔%s〕' % (k, u['type'], who))
            lines.append('EN: ' + u['en'].replace('\n', '\\n'))
            lines.append('JA: ' + ja.replace('\n', '\\n'))
            note = []
            if u['type'] == 'quest' and re.search('お前|貴様', ja):
                note.append('クエスト文に「お前」がある（本編のクエスト文は「あなた」か省略）')
            for e, j, rx in gl:
                if rx.search(u['en']) and j not in ja and len(e) > 3:
                    note.append('用語「%s→%s」が訳にない' % (e, j))
            if note:
                lines.append('注意: ' + '／'.join(note[:4]))
            lines.append('')
        open(R + '/work/review/job%02d.txt' % n, 'w', encoding='utf-8').write('\n'.join(lines))
        n += 1
    print(len(items), 'items,', n, 'jobs')


if __name__ == '__main__':
    main()
