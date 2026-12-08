# SpellForce 2 .cff container: 20-byte header, then chunks {u16 id,u16 a,u16 b,u32 clen,u16 c,u32 ulen, zlib data}
import zlib, struct
def chunks(path):
    d = open(path, 'rb').read(); p = 20; out = []
    while p + 16 <= len(d):
        cid, a, b, cl, c, ul = struct.unpack_from('<HHHIHI', d, p)
        raw = d[p+16:p+16+cl]
        data = zlib.decompress(raw) if c == 1 and cl else raw
        out.append(dict(id=cid, a=a, b=b, c=c, ulen=ul, off=p, data=data))
        p += 16 + cl
    return d[:20], out

def write(path, header, cs):
    out = bytearray(header)
    for c in cs:
        data = c['data']
        if c['c'] == 1:
            raw = zlib.compress(data, 9)
        else:
            raw = c['raw']
        out += struct.pack('<HHHIHI', c['id'], c['a'], c['b'], len(raw), c['c'], len(data) if c['c'] == 1 else c['ulen'])
        out += raw
    open(path, 'wb').write(out)

def ui_table(d):
    n = struct.unpack_from('<I', d, 0)[0]; p = 4; rec = []
    for i in range(n):
        t = d[p]; p += 1
        l = struct.unpack_from('<I', d, p)[0]; p += 4; k = d[p:p+l].decode('latin-1'); p += l
        l = struct.unpack_from('<I', d, p)[0]; p += 4; s = d[p:p+2*l].decode('utf-16le'); p += 2*l
        rec.append([t, k, s])
    return rec

def ui_pack(rec):
    out = bytearray(struct.pack('<I', len(rec)))
    for t, k, s in rec:
        kb = k.encode('latin-1'); sb = s.encode('utf-16le')
        out += bytes([t]) + struct.pack('<I', len(kb)) + kb + struct.pack('<I', len(sb)//2) + sb
    return bytes(out)
