"""Extract every translatable string of base/addon1 english.cff.
Writes work/units.jsonl: {"k": "B235A:0002E", "en": ..., "ctx": {...}}
 ctx.key  : dialogue key (0x235a, e.g. P300_CRY_04JANDRIM_T002_AVATAR) or UI key (0x232b)
 ctx.spk  : speaker taken from the dialogue key
 ctx.prev / ctx.next : neighbouring strings in the same chunk"""
import sys, os, json, re, zlib, struct
sys.path.insert(0, os.path.dirname(__file__))
import cff2, scan

GAME = os.path.join(os.path.dirname(__file__), '..', '..')
FILES = [('B', 'base'), ('A', 'addon1'), ('C', 'addon2'), ('D', 'dlc'), ('E', 'addon3')]
CHUNK = {0x233a: 'unit ability', 0x234b: 'building name', 0x234c: 'building', 0x234d: 'upgrade',
         0x235a: 'dialogue', 0x234f: 'item (armor)', 0x235b: 'item (weapon)', 0x235c: 'item quality',
         0x235d: 'item suffix', 0x2350: 'item (misc)', 0x2361: 'set item', 0x2351: 'object',
         0x2358: 'quest', 0x2353: 'skill', 0x2354: 'spell', 0x232b: 'UI', 0x2355: 'hero name',
         0x2356: 'unit/NPC name', 0x2357: 'unit type', 0x235f: 'upgrade', 0x2352: '', 0x2361: 'set item'}

KEYRE = re.compile(rb'\x01(.)\x00\x00\x00([A-Za-z0-9_\-]+)$', re.S)


def chunk_data(c):
    return zlib.decompress(c['data']) if c['c'] == 2 else c['data']


def units():
    for tag, sub in FILES:
        h, cs = cff2.chunks(os.path.join(GAME, sub, 'data', 'english.cff'))
        for c in cs:
            d = chunk_data(c)
            ss = scan.scan(d)
            prev_end = 0
            for i, (o, s) in enumerate(ss):
                ctx = {'type': CHUNK.get(c['id'], hex(c['id']))}
                gap = d[prev_end:o]
                if c['id'] == 0x235a:
                    m = KEYRE.search(gap[-80:])
                    if m:
                        k = m.group(2).decode()
                        ctx['key'] = k
                        mm = re.search(r'_T\d+[A-Z]?_(.+)$', k)
                        md = re.search(r'_DLG_(.+?)_\d+(PC)?$', k)
                        if mm:
                            ctx['spk'] = mm.group(1)
                        elif md:
                            ctx['spk'] = 'PLAYER (to %s)' % md.group(1) if md.group(2) else md.group(1)
                if c['id'] == 0x232b:
                    m = re.search(rb'([\x20-\x7e]+)$', gap)
                    if m and len(m.group(1)) > 2:
                        ctx['key'] = m.group(1).decode()
                if i > 0:
                    ctx['prev'] = ss[i - 1][1][:300]
                if i + 1 < len(ss):
                    ctx['next'] = ss[i + 1][1][:300]
                yield {'k': '%s%04X:%05X' % (tag, c['id'], o), 'en': s, 'ctx': ctx}
                prev_end = o + 4 + 2 * len(s)
    # DLC avatar presets: name strings inside dlc/data/GameData.cff chunk 0x2344 (tag G)
    h, cs = cff2.chunks(os.path.join(GAME, 'dlc', 'data', 'GameData.cff'))
    for c in cs:
        if c['id'] != 0x2344:
            continue
        for o, s in scan.scan(chunk_data(c)):
            if len(s) > 1 and s != 'TECH BABA':
                yield {'k': 'G%04X:%05X' % (c['id'], o), 'en': s, 'ctx': {'type': 'avatar name'}}


if __name__ == '__main__':
    out = os.path.join(os.path.dirname(__file__), '..', 'work', 'units.jsonl')
    n = 0
    with open(out, 'w', encoding='utf-8') as f:
        for u in units():
            f.write(json.dumps(u, ensure_ascii=False) + '\n')
            n += 1
    print(n, 'units ->', out)
