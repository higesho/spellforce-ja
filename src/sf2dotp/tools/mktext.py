"""Write SF2JP/text_ja.txt from work/units.jsonl and a {key: japanese} json.
usage: python tools/mktext.py TRANS.json OUT.txt"""
import sys, json, os

def esc(s):
    return s.replace('\\', '\\\\').replace('\t', '\\t').replace('\r', '\\r').replace('\n', '\\n')

def write(trans, out, units=None):
    units = units or [json.loads(l) for l in open(os.path.join(os.path.dirname(__file__), '..', 'work', 'units.jsonl'), encoding='utf-8')]
    n = 0
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# SpellForce 2 - Demons of the Past 日本語化 翻訳ファイル (UTF-8)\n')
        f.write('# 1行 = キー<TAB>英語<TAB>日本語。日本語の列だけを書き換えてください。\n')
        f.write('# 改行は \\n。英語の列がゲームの文と違う行は使われません。\n')
        for u in units:
            ja = trans.get(u['k'])
            if ja is None or ja == u['en']:
                continue
            f.write('%s\t%s\t%s\n' % (u['k'], esc(u['en']), esc(ja)))
            n += 1
    return n

if __name__ == '__main__':
    print(write(json.load(open(sys.argv[1], encoding='utf-8')), sys.argv[2]), 'lines')
