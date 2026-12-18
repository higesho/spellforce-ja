# Launch the game on a hidden desktop, wait until SteamStub has decrypted .text, dump the image, kill it.
#   python tools/memdump.py [seconds] -> work/dotp_mem.bin (image from 0x400000, size SizeOfImage)
import ctypes, ctypes.wintypes as W, os, sys, time, struct
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.abspath(os.path.join(ROOT, '..'))
EXE = os.path.join(GAME, 'SpellForce2DemonsofthePast.exe')
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
u32 = ctypes.WinDLL('user32', use_last_error=True)

class SI(ctypes.Structure):
    _fields_ = [('cb', W.DWORD), ('lpReserved', W.LPWSTR), ('lpDesktop', W.LPWSTR), ('lpTitle', W.LPWSTR),
                ('x', W.DWORD), ('y', W.DWORD), ('cx', W.DWORD), ('cy', W.DWORD), ('cxc', W.DWORD), ('cyc', W.DWORD),
                ('fill', W.DWORD), ('flags', W.DWORD), ('show', W.WORD), ('r2', W.WORD), ('r3', ctypes.c_void_p),
                ('i', W.HANDLE), ('o', W.HANDLE), ('e', W.HANDLE)]
class PI(ctypes.Structure):
    _fields_ = [('hp', W.HANDLE), ('ht', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]

def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 12
    u32.CreateDesktopW.restype = W.HANDLE
    d = u32.CreateDesktopW('sf2dotp_dump', None, None, 0, 0x10000000, None)
    si = SI(); si.cb = ctypes.sizeof(SI); si.lpDesktop = 'sf2dotp_dump'
    pi = PI()
    env = dict(os.environ, SteamAppId='245050', SteamGameId='245050')
    eb = ''.join('%s=%s\0' % kv for kv in env.items()) + '\0'
    ok = k32.CreateProcessW(EXE, None, None, None, False, 0x400, ctypes.c_wchar_p(eb), GAME, ctypes.byref(si), ctypes.byref(pi))
    if not ok: raise SystemExit('CreateProcess failed %d' % ctypes.get_last_error())
    import pefile
    pe = pefile.PE(EXE, fast_load=True)
    size = pe.OPTIONAL_HEADER.SizeOfImage
    time.sleep(secs)
    buf = ctypes.create_string_buffer(size)
    out = bytearray(size)
    for off in range(0, size, 0x1000):
        n = ctypes.c_size_t()
        if k32.ReadProcessMemory(W.HANDLE(pi.hp), ctypes.c_void_p(0x400000 + off), buf, 0x1000, ctypes.byref(n)):
            out[off:off + 0x1000] = buf.raw[:0x1000]
    code = W.DWORD(); k32.GetExitCodeProcess(W.HANDLE(pi.hp), ctypes.byref(code))
    print('exit code (259=running):', code.value)
    k32.TerminateProcess(W.HANDLE(pi.hp), 0)
    time.sleep(1)
    u32.CloseDesktop(W.HANDLE(d))
    open(os.path.join(ROOT, 'work', 'dotp_mem.bin'), 'wb').write(out)
    t = out[0x1000:0x1000 + 0x7aa000]
    import math, collections
    c = collections.Counter(t[:0x100000]); e = -sum(v / 0x100000 * math.log2(v / 0x100000) for v in c.values())
    print('dumped', size, 'text entropy(1MB)', round(e, 2))

main()
