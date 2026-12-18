# Drive the SpellForce 2 test game through the DLL's shared memory (never the foreground window).
#   python tools/win.py start [W H]        copy build/test/dinput8.dll, windowed config, launch with SF2JP_TEST=1
#   python tools/win.py shot NAME [W]      back-buffer capture -> capture/NAME.png (optional width)
#   python tools/win.py key K [K..] / hold K MS / move DX DY / pos X Y / click [X Y] [right] / wheel N / wait MS
#   python tools/win.py stop               kill the game, remove the DLL, restore the user's config.xml
import sys, os, time, mmap, struct, subprocess, shutil, ctypes, re
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.abspath(os.path.join(ROOT, '..'))
TITLE = 'SpellForce2 DotP SF2JP-TEST'
CFG = os.path.join(os.environ['USERPROFILE'], 'Documents', 'SpellForce2', 'config_dotp.xml')
CFG_SAVE = os.path.join(ROOT, 'work', 'config.xml.user')
SHM_SIZE = 4384
O_WR, O_RD, O_CMD, O_REQ, O_DONE, O_PATH, O_FRAME, O_BUSY = 4, 8, 12, 4108, 4112, 4116, 4376, 4380
MAGIC = 0x504a4653

DIK = {'esc': 1, 'enter': 0x1c, 'space': 0x39, 'tab': 0x0f, 'back': 0x0e, 'up': 0xc8, 'down': 0xd0,
       'left': 0xcb, 'right': 0xcd, 'lshift': 0x2a, 'lctrl': 0x1d, 'lalt': 0x38, 'pgup': 0xc9, 'pgdn': 0xd1,
       'home': 0xc7, 'end': 0xcf, 'del': 0xd3, 'minus': 0x0c, 'equals': 0x0d}
for i, c in enumerate('1234567890'): DIK[c] = 2 + i
for row, start in (('qwertyuiop', 0x10), ('asdfghjkl', 0x1e), ('zxcvbnm', 0x2c)):
    for i, c in enumerate(row): DIK[c] = start + i
for i in range(10): DIK['f%d' % (i + 1)] = 0x3b + i
DIK['f11'] = 0x57; DIK['f12'] = 0x58

def shm():
    m = mmap.mmap(-1, SHM_SIZE, tagname='SF2JP_TESTIO')
    if struct.unpack_from('<I', m, 0)[0] != MAGIC:
        raise SystemExit('game (test DLL) not running')
    return m

def push(m, *cmds):
    for c in cmds:
        while True:
            wr, rd = struct.unpack_from('<ii', m, O_WR)
            if wr - rd < 250: break
            time.sleep(0.02)
        c = list(c) + [0] * (4 - len(c))
        struct.pack_into('<4i', m, O_CMD + (wr & 255) * 16, *c)
        struct.pack_into('<i', m, O_WR, wr + 1)

def settle(m, timeout=30):
    t = time.time()
    while time.time() - t < timeout:
        wr, rd = struct.unpack_from('<ii', m, O_WR)
        busy = struct.unpack_from('<i', m, O_BUSY)[0]
        if wr == rd and not busy: return
        time.sleep(0.03)

def tap(m, k, hold=60, gap=80):
    code = DIK[k] if k in DIK else int(k, 0)
    push(m, (1, code), (6, hold), (2, code), (6, gap))

def shot(name, width=None):
    from PIL import Image
    m = shm()
    settle(m)
    os.makedirs(os.path.join(ROOT, 'capture'), exist_ok=True)
    bmp = os.path.join(ROOT, 'capture', name + '.bmp')
    if os.path.exists(bmp): os.remove(bmp)
    p = bmp.encode('mbcs') + b'\0'
    m[O_PATH:O_PATH + len(p)] = p
    req = struct.unpack_from('<i', m, O_REQ)[0] + 1
    struct.pack_into('<i', m, O_REQ, req)
    t = time.time()
    while struct.unpack_from('<i', m, O_DONE)[0] != req:
        if time.time() - t > 20: raise SystemExit('shot timeout (game paused?)')
        time.sleep(0.05)
    im = Image.open(bmp).convert('RGB')
    if width:
        w = int(width); im = im.resize((w, im.height * w // im.width), Image.LANCZOS)
    out = os.path.join(ROOT, 'capture', name + '.png')
    im.save(out)
    os.remove(bmp)
    print(out, im.size)

def find_window():
    return ctypes.windll.user32.FindWindowW(None, TITLE)

def set_cfg(w, h):
    # the user had no config_dotp.xml before testing (created by the first test run): stop() deletes it
    if not os.path.exists(CFG_SAVE):
        if os.path.exists(CFG): shutil.copy(CFG, CFG_SAVE)
        else: open(CFG_SAVE, 'w').write('ABSENT')
    if not os.path.exists(CFG):
        shutil.copy(os.path.join(ROOT, 'work', 'config_dotp.template.xml'), CFG)
    s = open(CFG, encoding='utf-8').read()
    s = re.sub(r'fullscreen="\d"', 'fullscreen="0"', s)
    s = re.sub(r'screenwidth="\d+"', 'screenwidth="%d"' % w, s)
    s = re.sub(r'screenheight="\d+"', 'screenheight="%d"' % h, s)
    s = re.sub(r'forcecheck(driver|settings)="\d"', r'forcecheck\1="0"', s)
    # copy the graphics-card fields from SpellForce 2's own config so FiD skips its first-run settings check dialog
    sf2 = os.path.join(os.path.dirname(CFG), 'config.xml')
    if os.path.exists(sf2):
        src = open(sf2, encoding='utf-8').read()
        for k in ('lastvendorid', 'lastdeviceid', 'lastdriverversion'):
            m = re.search(k + r'="([^"]*)"', src)
            if m: s = re.sub(k + r'="[^"]*"', k + '="' + m.group(1) + '"', s)
    open(CFG, 'w', encoding='utf-8').write(s)

def start(args):
    stop(quiet=True)
    w, h = (int(args[0]), int(args[1])) if len(args) >= 2 else (1600, 900)
    shutil.copy(os.path.join(ROOT, 'build', 'test', 'dinput8.dll'), os.path.join(GAME, 'dinput8.dll'))
    tj = os.path.join(ROOT, 'test', 'SF2JP')
    if os.path.isdir(tj):
        dst = os.path.join(GAME, 'SF2JP')
        if os.path.isdir(dst): shutil.rmtree(dst)
        shutil.copytree(tj, dst)
    set_cfg(w, h)
    env = dict(os.environ, SF2JP_TEST='1', SteamAppId='245050', SteamGameId='245050', **dict(e.split('=',1) for e in os.environ.get('SF2JP_ENV','').split(';') if e), SF2JP_LOG=os.path.join(ROOT, 'work', 'log.txt'))
    si = subprocess.STARTUPINFO()
    si.dwFlags = subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 4   # SW_SHOWNOACTIVATE
    subprocess.Popen([os.path.join(GAME, 'SpellForce2DemonsofthePast.exe')], cwd=GAME, env=env, startupinfo=si)
    t = time.time()
    while time.time() - t < 60:
        if find_window(): print('window up'); return
        time.sleep(0.5)
    print('window not found yet')

def stop(quiet=False):
    subprocess.run(['taskkill', '/IM', 'SpellForce2DemonsofthePast.exe', '/F'], capture_output=True)
    time.sleep(1.0)
    for p in (os.path.join(GAME, 'dinput8.dll'),):
        for i in range(10):
            try:
                if os.path.exists(p): os.remove(p)
                break
            except PermissionError:
                time.sleep(0.5)
    d = os.path.join(GAME, 'SF2JP')
    if os.path.isdir(d): shutil.rmtree(d, ignore_errors=True)
    if os.path.exists(CFG_SAVE):
        if open(CFG_SAVE, encoding='utf-8', errors='replace').read() == 'ABSENT':
            if os.path.exists(CFG): os.remove(CFG)
        else: shutil.copy(CFG_SAVE, CFG)
    if not quiet: print('stopped')

def main():
    a = sys.argv[1:]
    cmd = a[0]
    if cmd == 'start': start(a[1:]); return
    if cmd == 'stop': stop(); return
    if cmd == 'shot': shot(a[1], a[2] if len(a) > 2 else None); return
    m = shm()
    if cmd == 'key':
        for k in a[1:]: tap(m, k)
    elif cmd == 'hold':
        code = DIK[a[1]]; push(m, (1, code), (6, int(a[2])), (2, code))
    elif cmd == 'move':
        push(m, (3, int(a[1]), int(a[2])))
    elif cmd == 'chars':
        for ch in ' '.join(a[1:]): push(m, (10, ord(ch)), (6, 40))
    elif cmd == 'activate':
        push(m, (9, 0), (6, 300))
    elif cmd == 'pos':
        push(m, (8, int(a[1]), int(a[2])), (6, 150))
    elif cmd == 'click':
        # click [right] or click X Y [right]: X Y = client pixels (virtual cursor)
        r = [x for x in a[1:] if x != 'right']
        b = 1 if 'right' in a[1:] else 0
        # the UI only re-hit-tests on DirectInput axis motion: set the position, then nudge the mouse
        if len(r) >= 2: push(m, (8, int(r[0]), int(r[1])), (6, 100), (3, 1, 0), (6, 100), (3, -1, 0), (6, 150))
        push(m, (4, b), (6, 80), (5, b), (6, 120))
    elif cmd == 'wheel':
        push(m, (7, int(a[1])))
    elif cmd == 'wait':
        push(m, (6, int(a[1])))
    settle(m)

if __name__ == '__main__':
    main()
