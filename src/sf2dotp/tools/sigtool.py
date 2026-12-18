# 検索式フックの共通部品：メモリダンプ（SteamStub 復号後の像）と exe の再配置表から伏せ字付きパターンを作り、別の像で探す。
import struct, pefile

class Image:
    def __init__(self, exe, dump=None):
        pe = pefile.PE(exe)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        img = open(dump, 'rb').read() if dump else pe.get_memory_mapped_image()
        self.img = img
        for s in pe.sections:
            if s.Name.rstrip(b'\0') == b'.text':
                self.cva = self.base + s.VirtualAddress
                self.code = img[s.VirtualAddress:s.VirtualAddress + s.Misc_VirtualSize]
        self.reloc = set()
        for blk in pe.DIRECTORY_ENTRY_BASERELOC:
            for e in blk.entries:
                if e.type == 3: self.reloc.add(self.base + e.rva)
        C, cva = self.code, self.cva
        m = bytearray(len(C))
        for r in self.reloc:
            if cva <= r < cva + len(C) - 3:
                for k in range(4): m[r - cva + k] = 1
        for i in range(len(C) - 6):
            b = C[i]
            if b in (0xe8, 0xe9):
                t = cva + i + 5 + struct.unpack_from('<i', C, i + 1)[0]
                if cva <= t < cva + len(C):
                    for k in range(1, 5): m[i + k] = 1
            if b == 0x0f and 0x80 <= C[i + 1] <= 0x8f:
                t = cva + i + 6 + struct.unpack_from('<i', C, i + 2)[0]
                if cva <= t < cva + len(C):
                    for k in range(2, 6): m[i + k] = 1
        self.mask = m

    def rd(self, va, n): return self.img[va - self.base: va - self.base + n]
    def u32(self, va): return struct.unpack_from('<I', self.img, va - self.base)[0]

    def pattern(self, lo, hi):
        lo -= self.cva; hi -= self.cva
        return ' '.join('??' if self.mask[j] else '%02x' % self.code[j] for j in range(lo, hi))

    def find(self, pat, limit=3):
        """pat: '55 8b ?? ..' -> list of VAs in .text"""
        bs = pat.split()
        vals = [None if b == '??' else int(b, 16) for b in bs]
        k = next((j for j in range(len(vals) - 3) if None not in vals[j:j + 4]), None)
        key = bytes(vals[k:k + 4]); C = self.code; out = []
        i = C.find(key)
        while i >= 0:
            s = i - k
            if s >= 0 and s + len(vals) <= len(C) and all(v is None or C[s + j] == v for j, v in enumerate(vals)):
                out.append(self.cva + s)
                if len(out) >= limit: break
            i = C.find(key, i + 1)
        return out

    def make(self, va, pres=(0, 8, 16, 24, 32), minpost=12, others=()):
        """shortest pattern around va that is unique here (and, if given, unique in each of `others`)"""
        for post in range(minpost, 161, 4):
            for pre in pres:
                lo, hi = va - pre, va + post
                pat = self.pattern(lo, hi)
                if sum(1 for b in pat.split() if b != '??') < 10: continue
                if self.find(pat) != [lo]: continue
                if all(len(o.find(pat)) == 1 for o in others):
                    return pat, pre
        return None
