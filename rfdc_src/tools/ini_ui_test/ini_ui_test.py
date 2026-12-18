# ini_ui_test.py - 15.12d (C:\rx\TASK_artus_studio_ini_fa_rate_ui.md): checks of ArtUs Studio WITHOUT the probe (probe unplugged).
#   a1    - 10 passes of the ACI Gain slider over the whole range (TBM_SETPOS + WM_HSCROLL, TB_ENDTRACK at the end of a pass):
#           watchdog (hang_*.txt), main thread answer time (WM_NULL), [INI] lines of sc_interp.log, ini sections before / after exit
#   a3    - line density Low / High / Medium by the test message WM_APP+41 (the same function as a real density change),
#           Detail DR moved on Low and remembered; ini after exit has detail_dr_high / _medium / _low
#   a4    - knee mode list: flat -> exit -> start: flat; return_bright -> exit -> start: return_bright
#   shots - main window + tabs ACI, B Controls, Frame Averaging, RF Controls (dark_ui as in ini) -> <out>\<prefix>_<tab>.png
#   calshots - 18.12 (TASK_artus_studio_calibration_tab.md): Calibration tab (the last tab): snapshot; Phantom / Air / Verify in test mode
#   gridfix - 18.12c (TASK_artus_studio_calib_grid_fix.md): Calibration tab with the simulated SDK values (test mode): snapshot, texts,
#             overlap check; choice 10 MHz / 13, 18 mm / P0, P0-10 / High / 1 position -> counts; Phantom pass (grid rebuilt) -> choice kept;
#             real F9 key with the focus on a tab checkbox -> [KEY] F9 in the log; ini [calib] after exit
#   compshots - 18.12 (TASK_artus_studio_compound.md): ACI tab with the Compound row: snapshot, texts; Compound off / on, Geometry Naive / Corrected
#               (title message and status line after each), ini [compound] after exit
#           (error message + beep expected, nothing starts); a grid checkbox off and on (point count changes); Abort with no pass
# Every start: if sc_interp.log shows acquisition (frames/s > 0) the program is closed at once and this is written to the output.
# py ini_ui_test.py <step> <out dir> [prefix]
import ctypes, ctypes.wintypes as W, subprocess, time, os, sys, re, glob, configparser
from PIL import Image

REL = r'C:\rx\rfdc_src\x64\Release'
EXE = REL + r'\ArtUsStudio.exe'
INI = REL + r'\sc_interp.ini'
LOG = REL + r'\sc_interp.log'
u32 = ctypes.WinDLL('user32', use_last_error=True); u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); g32 = ctypes.WinDLL('gdi32'); k32 = ctypes.WinDLL('kernel32', use_last_error=True)
LRESULT = ctypes.c_ssize_t
u32.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]; u32.SendMessageW.restype = LRESULT
u32.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u32.SendMessageTimeoutW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM, W.UINT, W.UINT, ctypes.POINTER(ctypes.c_size_t)]
u32.GetDlgItem.argtypes = [W.HWND, ctypes.c_int]; u32.GetDlgItem.restype = W.HWND
u32.FindWindowExW.argtypes = [W.HWND, W.HWND, W.LPCWSTR, W.LPCWSTR]; u32.FindWindowExW.restype = W.HWND
u32.EnableWindow.argtypes = [W.HWND, W.BOOL]
k32.OpenProcess.restype = W.HANDLE
k32.VirtualAllocEx.argtypes = [W.HANDLE, W.LPVOID, ctypes.c_size_t, W.DWORD, W.DWORD]; k32.VirtualAllocEx.restype = W.LPVOID
k32.ReadProcessMemory.argtypes = [W.HANDLE, W.LPCVOID, W.LPVOID, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.VirtualFreeEx.argtypes = [W.HANDLE, W.LPVOID, ctypes.c_size_t, W.DWORD]
WM_HSCROLL, WM_COMMAND, WM_NULL, WM_SYSCOMMAND, SC_CLOSE = 0x114, 0x111, 0, 0x112, 0xF060
TBM_GETPOS, TBM_GETRANGEMIN, TBM_GETRANGEMAX, TBM_SETPOS = 0x400, 0x401, 0x402, 0x405
TB_THUMBTRACK, TB_ENDTRACK = 5, 8
CB_SETCURSEL, CB_GETCURSEL, CBN_SELCHANGE = 0x14E, 0x147, 1
TCM_GETITEMRECT = 0x130A
WM_LBUTTONDOWN, WM_LBUTTONUP = 0x201, 0x202
WM_TEST_DENSITY = 0x8000 + 41
DENS = {'Low': 8, 'Medium': 16, 'High': 32}
NEED_NO_DEVICE = os.environ.get('SC_NEED_NO_DEVICE') == '1'     # 16.12: start only in the ini test mode [test] no_device=1

OUT = sys.argv[2] if len(sys.argv) > 2 else '.'
os.makedirs(OUT, exist_ok=True)
REP = open(os.path.join(OUT, 'ini_ui_test_%s.txt' % sys.argv[1]), 'a', encoding='utf-8')
def say(*a):
    s = ' '.join(str(x) for x in a); print(s); REP.write(s + '\n'); REP.flush()

def windows_of(pid):
    res = []
    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def cb(h, l):
        p = W.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(h): res.append(h)
        return True
    u32.EnumWindows(cb, 0)
    return res

def title(h):
    b = ctypes.create_unicode_buffer(2048); u32.GetWindowTextW(h, b, 2048); return b.value

def log_size():
    return os.path.getsize(LOG) if os.path.exists(LOG) else 0

def log_tail(pos):
    with open(LOG, 'rb') as f:
        f.seek(pos); return f.read().decode('utf-8', 'replace')

def scanning(pos):
    # acquisition: [PERF] line "сбор X к/с" with X > 0, or I+Q frames received
    t = log_tail(pos)
    m = [float(x.replace(',', '.')) for x in re.findall(r'сбор ([0-9.,]+) к/с', t)]
    iq = [int(x) for x in re.findall(r'I/Q received (\d+)', t)]
    return (max(m) if m else 0) > 0 or (max(iq) if iq else 0) > 0, (max(m) if m else 0), (max(iq) if iq else 0)

class App:
    def start(self):
        self.hangs0 = set(glob.glob(REL + r'\hang_*.txt'))
        self.log0 = 0            # the program starts sc_interp.log anew (ScLogInit)
        env = dict(os.environ); env['__COMPAT_LAYER'] = 'RunAsInvoker'     # manifest asks for elevation; UI test without the probe runs with normal rights
        self.p = subprocess.Popen([EXE], cwd=REL, env=env)
        self.t0 = time.time()
        self.h = None
        for _ in range(300):
            ws = [w for w in windows_of(self.p.pid) if 'ArtUs' in title(w) or 'Studio' in title(w)]
            if ws: self.h = ws[0]; break
            time.sleep(0.1)
        if not self.h:
            ws = windows_of(self.p.pid)
            say('ERROR: main window not found; windows:', [title(w) for w in ws]); self.stop(); sys.exit(2)
        time.sleep(4.0)       # dark interface is applied by the 0.5 s tick; ACI tab status
        if NEED_NO_DEVICE:
            lg = log_tail(0)
            if '[TEST] ini [test] no_device=1' not in lg:
                say('ERROR: test mode line not in the log - the device may be opened -> program closed at once (SC_CLOSE)'); self.stop(); sys.exit(4)
            say('test mode confirmed in the log: Usgfw2 not opened')
        sc, fps, iq = scanning(self.log0)
        say('started pid %d, window "%s"; acquisition in the log: %s (frames/s %.1f, I/Q %d)' % (self.p.pid, title(self.h)[:120], 'YES' if sc else 'no', fps, iq))
        if sc:
            say('PROBE IS SCANNING -> program closed at once (SC_CLOSE)'); self.stop(); sys.exit(3)
        self.tab = u32.FindWindowExW(self.h, None, 'SysTabControl32', None)
        self.page = u32.GetDlgItem(self.tab, 0x5CED)
        return self

    def ping(self):
        r = ctypes.c_size_t(); t = time.perf_counter()
        ok = u32.SendMessageTimeoutW(self.h, WM_NULL, 0, 0, 0, 10000, ctypes.byref(r))
        return (time.perf_counter() - t) * 1000.0, bool(ok)

    def stop(self):
        u32.PostMessageW(self.h, WM_SYSCOMMAND, SC_CLOSE, 0)
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: say('ERROR: program did not end in 30 s'); return
        sc, fps, iq = scanning(self.log0)
        import shutil; shutil.copy(LOG, os.path.join(OUT, 'sc_interp_%s_%s.log' % (sys.argv[1], time.strftime('%H%M%S'))))
        new = sorted(set(glob.glob(REL + r'\hang_*.txt')) - self.hangs0)
        say('closed (exit code %s); acquisition during the run: %s; new watchdog reports: %d %s' % (self.p.returncode, 'YES' if sc else 'no', len(new), new))
        return new

    def tab_click(self, idx):
        PROCESS_ALL = 0x1F0FFF
        hp = k32.OpenProcess(PROCESS_ALL, False, self.p.pid)
        mem = k32.VirtualAllocEx(hp, None, 16, 0x3000, 0x04)
        u32.SendMessageW(self.tab, TCM_GETITEMRECT, idx, mem)
        rc = W.RECT(); n = ctypes.c_size_t()
        k32.ReadProcessMemory(hp, mem, ctypes.byref(rc), 16, ctypes.byref(n))
        k32.VirtualFreeEx(hp, mem, 0, 0x8000); k32.CloseHandle(hp)
        x, y = (rc.left + rc.right) // 2, (rc.top + rc.bottom) // 2
        lp = (y << 16) | (x & 0xFFFF)
        u32.PostMessageW(self.tab, WM_LBUTTONDOWN, 1, lp); u32.PostMessageW(self.tab, WM_LBUTTONUP, 0, lp)
        time.sleep(0.8)
        return u32.SendMessageW(self.tab, 0x130B, 0, 0)     # TCM_GETCURSEL

    def shot(self, path):
        # screen capture of the window (what is on the screen); PrintWindow renders trackbars through WM_PRINTCLIENT without NM_CUSTOMDRAW
        from PIL import ImageGrab
        u32.ShowWindow(self.h, 9); u32.SetForegroundWindow(self.h); u32.BringWindowToTop(self.h)
        time.sleep(0.7)
        rc = W.RECT(); u32.GetWindowRect(self.h, ctypes.byref(rc))
        try:
            im = ImageGrab.grab(bbox=(rc.left, rc.top, rc.right, rc.bottom), all_screens=True)
            if u32.GetForegroundWindow() == self.h and max(e[1] for e in im.getextrema()) > 30:
                im.save(path); return path
        except OSError: pass           # no interactive desktop for this session: screen grab fails
        say('note: screen grab not available - PrintWindow (PW_RENDERFULLCONTENT) used for', path)
        return self.shot_pw(path)

    def shot_pw(self, path):
        rc = W.RECT(); u32.GetWindowRect(self.h, ctypes.byref(rc))
        w, hgt = rc.right - rc.left, rc.bottom - rc.top
        for attempt in range(8):
            hdc = u32.GetWindowDC(self.h); mdc = g32.CreateCompatibleDC(hdc); bmp = g32.CreateCompatibleBitmap(hdc, w, hgt)
            g32.SelectObject(mdc, bmp)
            u32.PrintWindow(self.h, mdc, 2)
            buf = ctypes.create_string_buffer(w * hgt * 4)
            class BIH(ctypes.Structure):
                _fields_ = [('biSize', W.DWORD), ('biWidth', W.LONG), ('biHeight', W.LONG), ('biPlanes', W.WORD), ('biBitCount', W.WORD), ('biCompression', W.DWORD),
                            ('biSizeImage', W.DWORD), ('biXPelsPerMeter', W.LONG), ('biYPelsPerMeter', W.LONG), ('biClrUsed', W.DWORD), ('biClrImportant', W.DWORD)]
            bi = BIH(40, w, -hgt, 1, 32, 0, 0, 0, 0, 0, 0)
            g32.GetDIBits(mdc, bmp, 0, hgt, buf, ctypes.byref(bi), 0)
            g32.DeleteObject(bmp); g32.DeleteDC(mdc); u32.ReleaseDC(self.h, hdc)
            im = Image.frombuffer('RGBA', (w, hgt), buf, 'raw', 'BGRA', 0, 1).convert('RGB')
            ext = im.getextrema()
            if max(e[1] for e in ext) > 30: im.save(path); return path
            time.sleep(0.5)
        say('ERROR: snapshot stays black:', path)

def ini_sections():
    cp = configparser.RawConfigParser(strict=False, interpolation=None); cp.optionxform = str
    cp.read(INI, encoding='utf-8')
    return {s: dict(cp.items(s)) for s in cp.sections()}

def ini_set(sec, key, val):
    k32.WritePrivateProfileStringW(sec, key, val, INI)

def wait_log(pos, pat, timeout=5):
    t = time.time()
    while time.time() - t < timeout:
        m = re.findall(pat, log_tail(pos))
        if m: return m
        time.sleep(0.2)
    return []

step = sys.argv[1]
if step == 'a1':
    before = ini_sections()
    app = App().start()
    s = app.page and u32.GetDlgItem(app.page, 3104)
    lo, hi = u32.SendMessageW(s, TBM_GETRANGEMIN, 0, 0), u32.SendMessageW(s, TBM_GETRANGEMAX, 0, 0)
    p0 = u32.SendMessageW(s, TBM_GETPOS, 0, 0)
    say('Gain slider: range %d..%d, position at start %d' % (lo, hi, p0))
    logp = log_size()
    pings = []; steps = 0; t0 = time.perf_counter()
    for k in range(10):
        rng = range(lo, hi + 1) if k % 2 == 0 else range(hi, lo - 1, -1)
        for pos in rng:
            u32.SendMessageW(s, TBM_SETPOS, 1, pos)
            u32.SendMessageW(app.page, WM_HSCROLL, (pos << 16) | TB_THUMBTRACK, s); steps += 1
            if pos % 10 == 0: pings.append(app.ping()[0])
        u32.SendMessageW(app.page, WM_HSCROLL, TB_ENDTRACK, s)
        pings.append(app.ping()[0])
    dt = time.perf_counter() - t0
    time.sleep(2.0)
    last = u32.SendMessageW(s, TBM_GETPOS, 0, 0)
    say('10 passes, %d slider steps in %.2f s; main thread answer (WM_NULL) during the passes: mean %.1f ms, max %.1f ms (%d probes); last position %d' %
        (steps, dt, sum(pings) / len(pings), max(pings), len(pings), last))
    t = log_tail(logp)
    rel = re.findall(r'\[INI\] \[slider released\] ScAciApply: (\d+) calls, mean ([0-9.]+) ms, max ([0-9.]+) ms.*?ini: Put (\d+), queued (\d+), flushes (\d+), keys written (\d+)', t)
    for i, r in enumerate(rel): say('  pass %d: ScAciApply %s calls, mean %s ms, max %s ms; ini so far: Put %s, queued %s, flushes %s, keys written %s' % ((i + 1,) + r))
    wr = re.findall(r'\[INI\] written (\d+) key\(s\), (\d+) unchanged, ([0-9.]+) ms \(worker thread\)(.*)', t)
    say('  [INI] writes during the passes: %d flushes, keys written %d, flush time max %.1f ms' % (len(wr), sum(int(w[0]) for w in wr), max([float(w[2]) for w in wr] or [0])))
    for w in wr[:12]: say('    written %s key(s), %s unchanged, %s ms%s' % (w[0], w[1], w[2], w[3][:200]))
    lp2 = log_size()
    hangs = app.stop()
    t2 = log_tail(lp2)
    for l in re.findall(r'.*\[INI\].*', t2): say('  exit log:', l.strip()[:400])
    after = ini_sections()
    say('ini sections before %d, after %d; missing after: %s' % (len(before), len(after), sorted(set(before) - set(after))))
    for sec in sorted(set(before) | set(after)):
        b, a = before.get(sec, {}), after.get(sec, {})
        ch = [(k, b.get(k), a.get(k)) for k in sorted(set(b) | set(a)) if b.get(k) != a.get(k)]
        if ch: say('  [%s] changed: %s' % (sec, '; '.join('%s: %s -> %s' % c for c in ch)))
    exp = 20 + last      # ACI Gain slider: 20-80 dB, step 1 (label "Gain, dB (20-80, step 1 ...)"), position 0 = 20 dB
    say('ini gain after exit = %s (slider position %d = %d dB) -> %s' % (after.get('aci', {}).get('gain'), last, exp, 'OK' if after.get('aci', {}).get('gain') == str(exp) else 'DIFFERENT'))
    say('RESULT a1: watchdog reports %d -> %s' % (len(hangs or []), 'OK' if not hangs else 'FAILED'))
elif step == 'a3':
    app = App().start()
    logp = log_size()
    det = u32.GetDlgItem(app.page, 3132)
    def dens(name):
        p = log_size()
        u32.SendMessageW(app.h, WM_TEST_DENSITY, DENS[name], 0)
        time.sleep(0.6)
        m = wait_log(p, r'line density .*? -> %s: Detail DR ([0-9.]+) -> ([0-9.]+) dB \(([^)]*)\)' % name)
        t = title(app.h)
        pos = u32.SendMessageW(det, TBM_GETPOS, 0, 0)
        say('density %-6s: title "%s"; slider position %d; log: %s' % (name, re.sub(r'\s+', ' ', t)[:110], pos, m[-1] if m else '-'))
        return float(m[-1][1]) if m else None
    seq = []
    for n in ['High', 'Low', 'Medium', 'High']: seq.append((n, dens(n)))
    # move Detail DR on Low by +2 steps
    dens('Low')
    lo = u32.SendMessageW(det, TBM_GETPOS, 0, 0)
    u32.SendMessageW(det, TBM_SETPOS, 1, lo + 2); u32.SendMessageW(app.page, WM_HSCROLL, ((lo + 2) << 16) | TB_THUMBTRACK, det); u32.SendMessageW(app.page, WM_HSCROLL, TB_ENDTRACK, det)
    time.sleep(0.6)
    say('Detail DR slider on Low moved by 2 steps: position %d -> %d; title "%s"' % (lo, lo + 2, re.sub(r'\s+', ' ', title(app.h))[:110]))
    for n in ['High', 'Low', 'Medium', 'Low']: seq.append((n, dens(n)))
    app.stop()
    a = ini_sections().get('lcc', {})
    say('ini [lcc] after exit: detail_dr=%s, detail_dr_high=%s, detail_dr_medium=%s, detail_dr_low=%s' % (a.get('detail_dr'), a.get('detail_dr_high'), a.get('detail_dr_medium'), a.get('detail_dr_low')))
    say('sequence:', seq)
elif step == 'a4':
    names = {0: 'flat', 1: 'return', 2: 'return_bright'}
    for want in [0, 2]:
        app = App().start()
        cb = u32.GetDlgItem(app.page, 3135)
        cur = u32.SendMessageW(cb, CB_GETCURSEL, 0, 0)
        u32.SendMessageW(cb, CB_SETCURSEL, want, 0)
        u32.SendMessageW(app.page, WM_COMMAND, (CBN_SELCHANGE << 16) | 3135, cb)
        time.sleep(0.8)
        say('knee mode list: was %s -> chosen %s; title "%s"' % (names.get(cur), names[want], re.sub(r'\s+', ' ', title(app.h))[:120]))
        app.stop()
        say('ini [lcc] knee_mode after exit = %s' % ini_sections().get('lcc', {}).get('knee_mode'))
        app = App().start()
        cb = u32.GetDlgItem(app.page, 3135)
        got = u32.SendMessageW(cb, CB_GETCURSEL, 0, 0)
        say('after restart the list shows %s -> %s' % (names.get(got), 'OK' if got == want else 'FAILED'))
        app.stop()
elif step == 'shots':
    prefix = sys.argv[3] if len(sys.argv) > 3 else 'dark'
    app = App().start()
    tabs = [(2, 'aci'), (0, 'b_controls'), (1, 'frame_averaging'), (3, 'rf_controls')]
    if 'disabled' in prefix:
        # 16.12 item 3: some controls disabled from outside (EnableWindow), as in Run mode on the device
        u32.GetParent.restype = W.HWND; u32.GetParent.argtypes = [W.HWND]
        allw = []
        @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, l): allw.append(h); return True
        u32.EnumChildWindows(app.h, cb, 0)
        def rect(h):
            r = W.RECT(); u32.GetWindowRect(h, ctypes.byref(r)); return r
        names = {'B Standard', 'B WideView', 'B Compound', 'SCAN MODE B', 'SCAN MODE BCD', 'SCAN MODE BPW', 'Change Scan Direction', 'Steering',
                 'iq_bias_fix', 'TGC = 0', 'Cool tint', 'knee mode:', 'Play', 'Stop', 'Freeze after scanning'}
        dis = [h for h in allw if title(h) in names]
        st = [h for h in allw if title(h) == 'Steering']
        if st:
            sr = rect(st[0]); par = u32.GetParent(st[0])
            dis += [h for h in allw if title(h) in ('<', '>') and u32.GetParent(h) == par and sr.bottom <= rect(h).top <= sr.bottom + 80]
        for h in dis: u32.EnableWindow(h, False)
        time.sleep(0.5)
        say('disabled from outside (EnableWindow FALSE): %d controls: %s' % (len(dis), sorted(set(title(h) for h in dis))))
    for idx, name in tabs:
        cur = app.tab_click(idx)
        if cur != idx: say('ERROR: tab %d wanted, %d selected' % (idx, cur))
        p = app.shot(os.path.join(OUT, '%s_%s.png' % (prefix, name)))
        say('snapshot', p)
    t = log_tail(app.log0)
    m = re.findall(r'dark interface applied.*', t) or re.findall(r'\[TEST\].*', t)
    say('log:', m[-1][:900] if m else 'dark interface not applied (dark_ui=0)')
    app.stop()
elif step == 'gridfix':
    prefix = sys.argv[3] if len(sys.argv) > 3 else 'dark'
    app = App().start()
    n = u32.SendMessageW(app.tab, 0x1304, 0, 0); idx = n - 1
    ud = u32.FindWindowExW(app.tab, None, 'msctls_updown32', None)
    for first in range(n):
        u32.SendMessageW(app.tab, WM_HSCROLL, (first << 16) | 4, ud or 0); time.sleep(0.15)
        cur = app.tab_click(idx)
        if cur == idx: break
    page = u32.GetDlgItem(app.tab, 0x5CEE)
    say('Calibration tab %d selected %d; page %s' % (idx, cur, 'found' if page else 'NOT FOUND'))
    u32.GetDlgCtrlID.argtypes = [W.HWND]; u32.IsWindowVisible.argtypes = [W.HWND]
    def kids():
        allw = []
        @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, l): allw.append(h); return True
        u32.EnumChildWindows(page, cb, 0)
        return allw
    def rect(h):
        r = W.RECT(); u32.GetWindowRect(h, ctypes.byref(r)); return r
    def grid():
        g = {}
        for h in kids():
            i = u32.GetDlgCtrlID(h)
            if 3201 <= i <= 3227 and u32.IsWindowVisible(h):
                grp = 'freq' if i <= 3208 else 'focus' if i <= 3216 else 'power' if i <= 3219 else 'dens'
                g.setdefault(grp, []).append((i, title(h), u32.SendMessageW(h, 0xF0, 0, 0), h))
        return g
    def show(tag):
        g = grid()
        for k in ('freq', 'focus', 'power', 'dens'):
            say('   %s %-5s: %s' % (tag, k, ' | '.join('%s [%s]' % (t, 'x' if c else ' ') for _, t, c, _ in g.get(k, []))))
        return g
    def counts():
        c = [re.sub(r'\s+', ' ', title(h)) for h in kids() if title(h).startswith('Phantom pass:')]
        return c[0] if c else '-'
    def shot(name):
        p = app.shot(os.path.join(OUT, '%s_%s.png' % (prefix, name))); say('snapshot', p)
    shot('calib_grid')
    g = show('start')
    # overlap check: visible controls of the page whose rectangles intersect
    vis = [(h, rect(h)) for h in kids() if u32.IsWindowVisible(h) and rect(h).right > rect(h).left]
    ov = []
    for a in range(len(vis)):
        for b in range(a + 1, len(vis)):
            ra, rb = vis[a][1], vis[b][1]
            if ra.left < rb.right and rb.left < ra.right and ra.top < rb.bottom and rb.top < ra.bottom:
                ov.append('"%s" / "%s"' % (title(vis[a][0])[:30], title(vis[b][0])[:30]))
    say('overlapping visible controls on the page: %d %s' % (len(ov), ov[:10]))
    say('frequencies %d, focus %d, power %d, densities %d' % tuple(len(g.get(k, [])) for k in ('freq', 'focus', 'power', 'dens')))
    BM_CLICK = 0xF5
    want = {'freq': lambda t: t.startswith('10.00 MHz'), 'focus': lambda t: t in ('13 mm', '18 mm'), 'power': lambda t: t.startswith('P0 (') or t.startswith('P0-10'), 'dens': lambda t: t == 'High'}
    for k, f in want.items():
        for i, t, c, h in g.get(k, []):
            if bool(c) != f(t): u32.PostMessageW(h, BM_CLICK, 0, 0); time.sleep(0.15)
    pos = u32.GetDlgItem(page, 3232)
    u32.SendMessageW(pos, 0x14E, 0, 0); u32.PostMessageW(page, 0x111, (1 << 16) | 3232, pos); time.sleep(0.8)
    g1 = show('chosen')
    say('counts after the choice: %s' % counts())
    shot('calib_grid_chosen')
    u32.PostMessageW(u32.GetDlgItem(page, 3240), BM_CLICK, 0, 0); time.sleep(1.5)
    say('Phantom pass clicked (grid rebuilt): title "%s"' % re.sub(r'\s+', ' ', title(app.h))[:200])
    g2 = show('after rebuild')
    same = [(t, c) for _, t, c, _ in sum([g1.get(k, []) for k in ('freq', 'focus', 'power', 'dens')], [])] == [(t, c) for _, t, c, _ in sum([g2.get(k, []) for k in ('freq', 'focus', 'power', 'dens')], [])]
    say('choice after the rebuild: %s; counts %s' % ('UNCHANGED (OK)' if same else 'CHANGED (FAILED)', counts()))
    # real key: mouse click on the "13 mm" checkbox twice (focus there, state back), then F9
    h13 = [h for _, t, c, h in g2.get('focus', []) if t == '13 mm']
    if h13:
        u32.ShowWindow(app.h, 9)
        u32.keybd_event(0x12, 0, 0, 0); u32.keybd_event(0x12, 0, 2, 0)     # Alt: Windows lets this process bring the window to the front
        u32.SetForegroundWindow(app.h); time.sleep(0.5)
        say('main window in the foreground: %s' % ('yes' if u32.GetForegroundWindow() == app.h else 'NO'))
        r = rect(h13[0]); x, y = r.left + 8, (r.top + r.bottom) // 2
        u32.SetCursorPos(x, y)
        for _ in range(2):
            u32.mouse_event(2, 0, 0, 0, 0); u32.mouse_event(4, 0, 0, 0, 0); time.sleep(0.3)
        pos0 = log_size()
        u32.keybd_event(0x78, 0, 0, 0); time.sleep(0.05); u32.keybd_event(0x78, 0, 2, 0); time.sleep(2.0)
        t = log_tail(pos0)
        k = re.findall(r'.*\[KEY\] F9.*', t)
        say('F9 pressed with the focus on "13 mm": %s' % (k[0].strip()[:250] if k else 'NO [KEY] F9 LINE IN THE LOG (FAILED)'))
        show('after F9')
    # WM_KEYDOWN F9 posted to elements of the tab (the message goes through the message loop and PreTranslateMessage from that element,
    # as a key pressed with the focus there); the real key above needs the window in the foreground
    WM_KEYDOWN, WM_KEYUP = 0x100, 0x101
    for cid, nm in ((None, 'checkbox "13 mm"'), (3235, 'Comment edit'), (3232, 'Positions list'), (3240, 'Phantom pass button')):
        h = h13[0] if cid is None and h13 else u32.GetDlgItem(page, cid) if cid else None
        if not h: continue
        pos0 = log_size()
        u32.PostMessageW(h, WM_KEYDOWN, 0x78, 0x00430001); u32.PostMessageW(h, WM_KEYUP, 0x78, 0xC0430001); time.sleep(1.5)
        k = re.findall(r'.*\[KEY\] F9.*', log_tail(pos0))
        say('F9 (WM_KEYDOWN) to %s: %s' % (nm, 'log: ' + k[0].strip()[:200] if k else 'NO [KEY] F9 LINE (FAILED)'))
    t = log_tail(app.log0)
    for l in re.findall(r'.*\[CALIB\].*(?:frequency|density|focus mode).*', t)[:4]: say('log:', l.strip()[:330])
    app.stop()
    say('ini [calib] after exit: %s' % {k: v for k, v in ini_sections().get('calib', {}).items() if k in ('freq_off', 'focus_on', 'power_on', 'densities', 'positions')})
elif step == 'compshots':
    prefix = sys.argv[3] if len(sys.argv) > 3 else 'dark'
    app = App().start()
    cur = app.tab_click(2)
    say('ACI tab selected: %s' % ('yes' if cur == 2 else 'NO (%d)' % cur))
    u32.GetDlgCtrlID.argtypes = [W.HWND]; u32.IsWindowVisible.argtypes = [W.HWND]
    u32.GetParent.restype = W.HWND; u32.GetParent.argtypes = [W.HWND]
    def kids():
        allw = []
        @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, l): allw.append(h); return True
        u32.EnumChildWindows(app.h, cb, 0)
        return allw
    def byid(i):
        for h in kids():
            if u32.GetDlgCtrlID(h) == i and u32.IsWindowVisible(h): return h
        return None
    def comp_texts():
        return [re.sub(r'\s+', ' ', title(h)) for h in kids() if u32.IsWindowVisible(h) and ('Compound' in title(h) or 'Geometry' in title(h))]
    def shot(name):
        p = app.shot(os.path.join(OUT, '%s_%s.png' % (prefix, name))); say('snapshot', p)
    shot('aci_compound')
    chk, cb = byid(3139), byid(3140)
    say('Compound checkbox (3139): %s, checked %s; Geometry list (3140): %s, selection %s' % ('found' if chk else 'NOT FOUND', u32.SendMessageW(chk, 0xF0, 0, 0) if chk else '-',
        'found' if cb else 'NOT FOUND', u32.SendMessageW(cb, 0x147, 0, 0) if cb else '-'))
    say('texts with Compound / Geometry:'); [say('   ', s[:220]) for s in comp_texts()]
    BM_CLICK, CB_SETCURSEL, WM_COMMAND, CBN_SELCHANGE = 0xF5, 0x14E, 0x111, 1
    def after(what):
        time.sleep(1.2)
        say('%s: title "%s"' % (what, re.sub(r'\s+', ' ', title(app.h))[:200]))
        say('   status: %s' % ([s[:200] for s in comp_texts() if s.startswith('Compound')][-1:] or '-'))
    if chk:
        u32.PostMessageW(chk, BM_CLICK, 0, 0); after('Compound clicked (off)'); shot('aci_compound_off')
        u32.PostMessageW(chk, BM_CLICK, 0, 0); after('Compound clicked (on)')
    if cb:
        par = u32.GetParent(cb)
        for sel, nm in ((1, 'Naive'), (0, 'Corrected')):
            u32.SendMessageW(cb, CB_SETCURSEL, sel, 0)
            u32.PostMessageW(par, WM_COMMAND, (CBN_SELCHANGE << 16) | 3140, cb); after('Geometry -> %s' % nm)
            if sel == 1: shot('aci_compound_naive')
    t = log_tail(app.log0)
    for l in re.findall(r'.*\[COMPOUND\].*', t)[:12]: say('log:', l.strip()[:300])
    app.stop()
    say('ini [compound] after exit: %s' % dict(ini_sections().get('compound', {})))
elif step == 'calshots':
    # 18.12: Calibration tab - the last tab; the tab strip is scrolled with WM_HSCROLL (SB_THUMBPOSITION) until the tab is visible
    prefix = sys.argv[3] if len(sys.argv) > 3 else 'dark'
    app = App().start()
    n = u32.SendMessageW(app.tab, 0x1304, 0, 0)      # TCM_GETITEMCOUNT
    idx = n - 1
    ud = u32.FindWindowExW(app.tab, None, 'msctls_updown32', None)
    for first in range(n):
        u32.SendMessageW(app.tab, WM_HSCROLL, (first << 16) | 4, ud or 0)    # SB_THUMBPOSITION
        time.sleep(0.15)
        cur = app.tab_click(idx)
        if cur == idx: break
    say('tabs %d, Calibration tab index %d, selected %d' % (n, idx, cur))
    page = u32.GetDlgItem(app.tab, 0x5CEE)
    say('Calibration page window: %s' % ('found' if page else 'NOT FOUND'))
    def texts():
        allw = []
        @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def cb(h, l): allw.append(h); return True
        u32.EnumChildWindows(page, cb, 0)
        return [re.sub(r'\s+', ' ', title(h)) for h in allw if title(h)]
    def shot(name):
        p = app.shot(os.path.join(OUT, '%s_%s.png' % (prefix, name))); say('snapshot', p)
    shot('calibration')
    tx = texts()
    say('texts on the tab (%d):' % len(tx)); [say('   ', s[:200]) for s in tx]
    BM_CLICK = 0xF5
    for bid, name in ((3240, 'Phantom pass'), (3241, 'Air pass'), (3242, 'Verify'), (3243, 'Abort')):
        b = u32.GetDlgItem(page, bid)
        en = u32.IsWindowEnabled(b)
        u32.PostMessageW(b, BM_CLICK, 0, 0); time.sleep(1.2)
        st = [s for s in texts() if 'not started' in s or 'Abort' in s and 'no pass' in s]
        say('%s (enabled %d): title "%s"; tab: %s' % (name, en, re.sub(r'\s+', ' ', title(app.h))[:160], st[-1][:160] if st else '-'))
        if bid == 3240: shot('calibration_phantom_testmode')
    cnt0 = [s for s in texts() if s.startswith('Phantom pass:')]
    cb1 = u32.GetDlgItem(page, 3201)
    u32.PostMessageW(cb1, BM_CLICK, 0, 0); time.sleep(1.0)
    cnt1 = [s for s in texts() if s.startswith('Phantom pass:')]
    shot('calibration_grid_8mhz_off')
    u32.PostMessageW(cb1, BM_CLICK, 0, 0); time.sleep(1.0)
    cnt2 = [s for s in texts() if s.startswith('Phantom pass:')]
    say('points: before "%s"' % (cnt0[0][:90] if cnt0 else '-'))
    say('        8 MHz off "%s"' % (cnt1[0][:90] if cnt1 else '-'))
    say('        8 MHz on again "%s" -> %s' % (cnt2[0][:90] if cnt2 else '-', 'OK (back)' if cnt0 == cnt2 and cnt0 != cnt1 else 'CHECK'))
    app.stop()
    sec = ini_sections().get('calib', {})
    say('ini [calib] after exit: %s' % dict(sec))
elif step == 'setdark':
    ini_set('display', 'dark_ui', sys.argv[3]); say('ini [display] dark_ui =', sys.argv[3])
