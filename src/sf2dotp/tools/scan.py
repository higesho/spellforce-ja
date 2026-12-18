# heuristic UTF-16 string finder for SpellForce 2 english.cff tables: [u32 n][n UTF-16 chars]
import struct, re
def ok(s):
    return all((0x20 <= ord(c) < 0x2500 or c in '\n\r\t') for c in s) and re.search('[A-Za-z0-9%]', s)
def scan(d):
    out = []; p = 0
    while p + 4 <= len(d):
        n = struct.unpack_from('<I', d, p)[0]
        if 1 <= n <= 8000 and p + 4 + 2 * n <= len(d):
            try: s = d[p+4:p+4+2*n].decode('utf-16le')
            except UnicodeDecodeError: s = None
            if s and ok(s):
                out.append((p, s)); p += 4 + 2 * n; continue
        p += 1
    return out
