"""Check a translated chunk: python tools/checkchunk.py c003 [n001 ...]   (exit 0 = OK)"""
import json, re, sys, os, collections
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
VAR = re.compile(r'%\d+%')
TAG = re.compile(r'<[^<>]*>')
ENG = re.compile(r"[A-Za-z][a-z']+(?:[ ,]+[A-Za-z][a-z']+){2,}")
JP = re.compile(r'[぀-ヿ㐀-鿿]')
ALLOW = re.compile(r'SpellForce|Click&amp;Fight|THQ|Nordic|Phenomic|JoWooD|Windows|DirectX|Steam|GameSpy|Internet|http\S*|www\.\S*|\S+@\S+|'
                   r'CTRL|Ctrl|ALT|Alt|SHIFT|Shift|ESC|Esc|DELETE|END|HOME|PAGE ?UP|PAGE ?DOWN|INSERT|ENTER|Enter|SPACE|TAB|F\d+')


def bad_char(s):
    for ch in s:
        if ord(ch) < 0x80:
            continue
        if ch in '～－':
            continue
        try:
            ch.encode('euc_jp')
        except UnicodeEncodeError:
            return ch
    return None


def check(name):
    ch = json.load(open(R + '/text/chunks/%s.json' % name, encoding='utf-8'))
    p = R + '/text/out/%s.json' % name
    if not os.path.exists(p):
        return ['missing output file text/out/%s.json' % name]
    try:
        out = json.load(open(p, encoding='utf-8'))
    except Exception as e:
        return ['JSON error: %s' % e]
    if not isinstance(out, dict):
        return ['the file must be one JSON object {"key": "translation", ...}']
    errs = []
    keys = {it['k'] for it in ch['items']}
    for k in out:
        if k not in keys:
            errs.append('%s: unknown key' % k)
    for it in ch['items']:
        k, en = it['k'], it['en']
        j = out.get(k)
        if j is None:
            errs.append('%s: missing' % k)
            continue
        if not isinstance(j, str) or not j.strip():
            errs.append('%s: empty' % k)
            continue
        if collections.Counter(VAR.findall(en)) != collections.Counter(VAR.findall(j)):
            errs.append('%s: %%N%% variables differ. en=%s ja=%s' % (k, VAR.findall(en), VAR.findall(j)))
        if en.count('%') != j.count('%'):
            errs.append('%s: number of "%%" differs (keep half-width %%)' % k)
        if collections.Counter(TAG.findall(en)) != collections.Counter(TAG.findall(j)):
            errs.append('%s: <tags> differ (keep every <...> tag exactly). en=%s ja=%s' % (k, TAG.findall(en), TAG.findall(j)))
        rest = TAG.sub('', j)
        if '<' in rest or '>' in rest:
            errs.append('%s: "<" or ">" outside a tag is not allowed' % k)
        if en.count('&') != j.count('&'):
            errs.append('%s: "&" may only appear where the English has it' % k)
        if en.count('\n') != j.count('\n'):
            errs.append('%s: keep the same number of line breaks as the English' % k)
        b = bad_char(j)
        if b:
            errs.append('%s: character %r cannot be used (JIS X 0208 only)' % (k, b))
        body = ALLOW.sub('', TAG.sub('', j))
        m = ENG.search(body)
        if m:
            errs.append('%s: English left: "%s"' % (k, m.group(0)[:60]))
        if not JP.search(j) and re.search(r'[a-z]{3}', TAG.sub('', en)):
            errs.append('%s: not translated: "%s"' % (k, j[:60]))
    return errs


if __name__ == '__main__':
    bad = 0
    for name in sys.argv[1:]:
        e = check(name)
        if e:
            bad += 1
            print('%s: %d problems' % (name, len(e)))
            for x in e[:40]:
                print('  ' + x)
        else:
            print('%s: OK' % name)
    sys.exit(1 if bad else 0)
