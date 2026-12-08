# SpellForce 2 .pak reader: "PAK\x01", dir_off, dir_ulen, dir_clen; dir = zlib(count, {u32 len, name, u32 start, u32 end})
import zlib, struct, os, glob, sys
GAME = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
def entries(path):
    with open(path, 'rb') as f:
        m, off, ul, cl = struct.unpack('<4sIII', f.read(16))
        f.seek(off); r = zlib.decompress(f.read(cl))
    n = struct.unpack_from('<I', r, 0)[0]; p = 4; out = []
    for _ in range(n):
        l = struct.unpack_from('<I', r, p)[0]; p += 4
        name = r[p:p+l].decode('latin-1'); p += l
        a, b = struct.unpack_from('<II', r, p); p += 8
        out.append((name, a, b))
    return out
def all_paks():
    ps = []
    for d in ('base', 'addon1'):
        ps += sorted(glob.glob(os.path.join(GAME, d, 'pak', '*.pak')))
    return ps
def read(path, a, b):
    with open(path, 'rb') as f:
        f.seek(a); return f.read(b - a)
if __name__ == '__main__':
    with open(sys.argv[1], 'w', encoding='utf-8') as o:
        for p in all_paks():
            for name, a, b in entries(p):
                o.write('%s\t%s\t%d\n' % (os.path.basename(p), name, b - a))
