# work/movie/units.json + text/movies_ja.txt -> text/movies.json {"movies": [{"name", "subs": [[t0, t1, ja, en], ...]}]}
#   python -X utf8 tools/movie_build.py
import os, json
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
U = json.load(open(os.path.join(ROOT, 'work', 'movie', 'units.json'), encoding='utf-8'))


def main():
    movies, cur = [], None
    for ln in open(os.path.join(ROOT, 'text', 'movies_ja.txt'), encoding='utf-8'):
        ln = ln.rstrip('\n')
        if not ln or ln.startswith('#'): continue
        if ln.startswith('== '):
            cur = {'name': ln[3:].strip(), 'subs': [], 'used': set()}
            movies.append(cur)
            continue
        key, ja = ln.split('\t')
        if key.startswith('@'):
            a, b = map(int, key[1:].split('-'))
            cur['subs'].append([a, b, ja, ''])
            continue
        a, b = (key.split('-') + [key])[:2]
        a, b = int(a), int(b)
        us = U[cur['name']][a:b + 1]
        assert len(us) == b - a + 1, (cur['name'], key)
        for i in range(a, b + 1):
            assert i not in cur['used'], (cur['name'], i)
            cur['used'].add(i)
        if ja != '-':
            cur['subs'].append([us[0][0], us[-1][1], ja, ' '.join(u[2] for u in us)])
    for m in movies:
        if m['used']:
            miss = set(range(len(U[m['name']]))) - m['used']
            assert not miss, (m['name'], sorted(miss))
        del m['used']
        s = m['subs']
        for i, x in enumerate(s):
            nxt = s[i + 1][0] if i + 1 < len(s) else x[1] + 3000
            want = max(x[1] + 500, x[0] + 1200 + 60 * len(x[2]))
            x[1] = max(x[1], min(want, nxt - 40))
            assert len(x[2]) <= 60, (m['name'], x[2])
    json.dump({'movies': movies}, open(os.path.join(ROOT, 'text', 'movies.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print(len(movies), 'movies', sum(len(m['subs']) for m in movies), 'subs')


if __name__ == '__main__':
    main()
