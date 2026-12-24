# fa_ui_test.py - 24.12c (TASK_artus_studio_fa_single.md, section 3): ArtUs Studio WITHOUT the device ([test] no_device=1, set here and
# removed at the end: the ini is copied before and put back after the run). Frame Averaging tab with ACI on / off, every ACI FA control
# -> [aci_fa] in the ini, slider log lines (one per stop), Shift+F2 with ACI on, F2 switches the tab, snapshots of the tab and of the
# window after compound / FA / LCC / F2 and after an ini error (F9), Settings tab line of the computer.
# py fa_ui_test.py <out dir>
import ctypes, ctypes.wintypes as W, subprocess, time, os, sys, re, glob, shutil, configparser
from PIL import Image

REL = r'C:\rx\rfdc_src\x64\Release'
EXE = REL + r'\ArtUsStudio.exe'
INI = REL + r'\sc_interp.ini'
LOG = REL + r'\sc_interp.log'
OUT = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\fa_single\ui'
os.makedirs(OUT, exist_ok=True)
BAK = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sc_interp.ini.before_ui')

u32 = ctypes.WinDLL('user32', use_last_error=True); u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); g32 = ctypes.WinDLL('gdi32'); k32 = ctypes.WinDLL('kernel32', use_last_error=True)
LRESULT = ctypes.c_ssize_t
u32.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]; u32.SendMessageW.restype = LRESULT
u32.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u32.GetDlgItem.argtypes = [W.HWND, ctypes.c_int]; u32.GetDlgItem.restype = W.HWND
u32.FindWindowExW.argtypes = [W.HWND, W.HWND, W.LPCWSTR, W.LPCWSTR]; u32.FindWindowExW.restype = W.HWND
u32.GetParent.restype = W.HWND; u32.GetParent.argtypes = [W.HWND]
u32.GetDlgCtrlID.argtypes = [W.HWND]; u32.IsWindowVisible.argtypes = [W.HWND]; u32.IsWindowEnabled.argtypes = [W.HWND]
k32.OpenProcess.restype = W.HANDLE
k32.VirtualAllocEx.argtypes = [W.HANDLE, W.LPVOID, ctypes.c_size_t, W.DWORD, W.DWORD]; k32.VirtualAllocEx.restype = W.LPVOID
k32.ReadProcessMemory.argtypes = [W.HANDLE, W.LPCVOID, W.LPVOID, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.VirtualFreeEx.argtypes = [W.HANDLE, W.LPVOID, ctypes.c_size_t, W.DWORD]
WM_HSCROLL, WM_COMMAND, WM_SYSCOMMAND, SC_CLOSE = 0x114, 0x111, 0x112, 0xF060
TBM_GETPOS, TBM_GETRANGEMIN, TBM_GETRANGEMAX, TBM_SETPOS = 0x400, 0x401, 0x402, 0x405
TB_THUMBTRACK, TB_ENDTRACK = 5, 8
CB_SETCURSEL, CB_GETCURSEL, CBN_SELCHANGE = 0x14E, 0x147, 1
BM_CLICK, BM_GETCHECK = 0xF5, 0xF0
TCM_GETITEMRECT, TCM_GETCURSEL, TCM_GETITEMCOUNT = 0x130A, 0x130B, 0x1304
WM_LBUTTONDOWN, WM_LBUTTONUP = 0x201, 0x202
WM_SC_KEY = 0x8000 + 21
VK_F2, VK_F9, VK_SHIFT = 0x71, 0x78, 0x10

REP = open(os.path.join(OUT, 'fa_ui_test.txt'), 'w', encoding='utf-8')
try: sys.stdout.reconfigure(encoding='utf-8', errors='replace')
except Exception: pass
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
    b = ctypes.create_unicode_buffer(4096); u32.GetWindowTextW(h, b, 4096); return b.value

def kids(h):
    allw = []
    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def cb(x, l): allw.append(x); return True
    u32.EnumChildWindows(h, cb, 0)
    return allw

def log_size():
    return os.path.getsize(LOG) if os.path.exists(LOG) else 0

def log_tail(pos):
    with open(LOG, 'rb') as f:
        f.seek(pos); return f.read().decode('utf-8', 'replace')

def ini_get(sec, key):
    cp = configparser.RawConfigParser(strict=False, interpolation=None); cp.optionxform = str
    cp.read(INI, encoding='utf-8')
    return cp.get(sec, key, fallback=None)

def ini_set(sec, key, val):
    k32.WritePrivateProfileStringW(sec, key, val, INI)

def wait_ini(sec, key, want, timeout=4.0):
    t = time.time()
    while time.time() - t < timeout:
        v = ini_get(sec, key)
        if v == want: return v
        time.sleep(0.25)
    return ini_get(sec, key)

class App:
    def start(self):
        env = dict(os.environ); env['__COMPAT_LAYER'] = 'RunAsInvoker'
        self.p = subprocess.Popen([EXE], cwd=REL, env=env)
        self.h = None
        for _ in range(300):
            ws = [w for w in windows_of(self.p.pid) if 'ArtUs' in title(w) or 'Studio' in title(w)]
            if ws: self.h = ws[0]; break
            time.sleep(0.1)
        if not self.h:
            say('ERROR: main window not found'); self.p.kill(); return None
        time.sleep(4.0)
        lg = log_tail(0)
        if '[TEST] ini [test] no_device=1' not in lg:
            say('ERROR: test mode line not in the log - closed at once'); self.stop(); return None
        say('started pid %d; test mode confirmed in the log (Usgfw2 not opened)' % self.p.pid)
        if re.search(r'I/Q received [1-9]', lg): say('ACQUISITION SEEN -> closed at once'); self.stop(); return None
        self.tab = u32.FindWindowExW(self.h, None, 'SysTabControl32', None)
        return self

    def stop(self):
        u32.PostMessageW(self.h, WM_SYSCOMMAND, SC_CLOSE, 0)
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: say('ERROR: program did not end in 30 s'); return
        shutil.copy(LOG, os.path.join(OUT, 'sc_interp_ui.log'))
        say('closed (exit code %s)' % self.p.returncode)

    def tab_click(self, idx):
        hp = k32.OpenProcess(0x1F0FFF, False, self.p.pid)
        mem = k32.VirtualAllocEx(hp, None, 16, 0x3000, 0x04)
        u32.SendMessageW(self.tab, TCM_GETITEMRECT, idx, mem)
        rc = W.RECT(); n = ctypes.c_size_t()
        k32.ReadProcessMemory(hp, mem, ctypes.byref(rc), 16, ctypes.byref(n))
        k32.VirtualFreeEx(hp, mem, 0, 0x8000); k32.CloseHandle(hp)
        x, y = (rc.left + rc.right) // 2, (rc.top + rc.bottom) // 2
        lp = (y << 16) | (x & 0xFFFF)
        u32.PostMessageW(self.tab, WM_LBUTTONDOWN, 1, lp); u32.PostMessageW(self.tab, WM_LBUTTONUP, 0, lp)
        time.sleep(0.8)
        return u32.SendMessageW(self.tab, TCM_GETCURSEL, 0, 0)

    def front(self):
        u32.ShowWindow(self.h, 9)
        u32.keybd_event(0x12, 0, 0, 0); u32.keybd_event(0x12, 0, 2, 0)
        u32.SetForegroundWindow(self.h); u32.BringWindowToTop(self.h); time.sleep(0.5)
        return u32.GetForegroundWindow() == self.h

    def shot(self, name):
        path = os.path.join(OUT, name + '.png')
        from PIL import ImageGrab
        self.front()
        rc = W.RECT(); u32.GetWindowRect(self.h, ctypes.byref(rc))
        try:
            im = ImageGrab.grab(bbox=(rc.left, rc.top, rc.right, rc.bottom), all_screens=True)
            if u32.GetForegroundWindow() == self.h and max(e[1] for e in im.getextrema()) > 30:
                im.save(path); say('snapshot', path); return path
        except OSError: pass
        return self.shot_pw(path)

    def shot_pw(self, path):
        # no interactive foreground for this session: PrintWindow (PW_RENDERFULLCONTENT) of the window
        rc = W.RECT(); u32.GetWindowRect(self.h, ctypes.byref(rc))
        w, hgt = rc.right - rc.left, rc.bottom - rc.top
        class BIH(ctypes.Structure):
            _fields_ = [('biSize', W.DWORD), ('biWidth', W.LONG), ('biHeight', W.LONG), ('biPlanes', W.WORD), ('biBitCount', W.WORD), ('biCompression', W.DWORD),
                        ('biSizeImage', W.DWORD), ('biXPelsPerMeter', W.LONG), ('biYPelsPerMeter', W.LONG), ('biClrUsed', W.DWORD), ('biClrImportant', W.DWORD)]
        for attempt in range(8):
            hdc = u32.GetWindowDC(self.h); mdc = g32.CreateCompatibleDC(hdc); bmp = g32.CreateCompatibleBitmap(hdc, w, hgt)
            g32.SelectObject(mdc, bmp)
            u32.PrintWindow(self.h, mdc, 2)
            buf = ctypes.create_string_buffer(w * hgt * 4)
            bi = BIH(40, w, -hgt, 1, 32, 0, 0, 0, 0, 0, 0)
            g32.GetDIBits(mdc, bmp, 0, hgt, buf, ctypes.byref(bi), 0)
            g32.DeleteObject(bmp); g32.DeleteDC(mdc); u32.ReleaseDC(self.h, hdc)
            im = Image.frombuffer('RGBA', (w, hgt), buf, 'raw', 'BGRA', 0, 1).convert('RGB')
            if max(e[1] for e in im.getextrema()) > 30:
                im.save(path); say('snapshot (PrintWindow)', path); return path
            time.sleep(0.5)
        say('ERROR: snapshot stays black:', path)

    def select_page(self, pid=None, text=None):
        # tab whose page (child id pid of the tab) or a visible control with the text is shown; the strip is scrolled (SB_THUMBPOSITION)
        # TCM_SETCURFOCUS on a tab control without TCS_BUTTONS selects the tab and sends TCN_SELCHANGING / TCN_SELCHANGE (as a click)
        n = u32.SendMessageW(self.tab, TCM_GETITEMCOUNT, 0, 0)
        for i in range(n):
            u32.SendMessageW(self.tab, 0x1330, i, 0); time.sleep(0.6)
            if pid is not None:
                pg = u32.GetDlgItem(self.tab, pid)
                if pg and u32.IsWindowVisible(pg): return i
            if text is not None:
                for h in kids(self.h):
                    if u32.IsWindowVisible(h) and title(h).startswith(text): return i
        return -1

    def key(self, vk):
        return u32.SendMessageW(self.h, WM_SC_KEY, vk, 0)

    def msgline(self):
        # the message line: a static of the main window whose text changed last - report all visible statics of the main window
        # below the image (status lines) that are not empty
        out = []
        for h in kids(self.h):
            if u32.GetParent(h) != self.h or not u32.IsWindowVisible(h): continue
            cls = ctypes.create_unicode_buffer(64); u32.GetClassNameW(h, cls, 64)
            if cls.value != 'Static': continue
            t = re.sub(r'\s+', ' ', title(h)).strip()
            if t: out.append(t)
        return out

def page_texts(page):
    return [re.sub(r'\s+', ' ', title(h)).strip() for h in kids(page) if u32.IsWindowVisible(h) and title(h).strip()]

def byid(page, i):
    return u32.GetDlgItem(page, i)

def main():
    if not os.path.exists(BAK):
        shutil.copy2(INI, BAK); say('ini copied to', BAK)
    else:
        say('ini copy exists, kept:', BAK)
    ini_set('test', 'no_device', '1')
    say('ini [test] no_device=1 set for this run')
    app = App().start()
    if not app: return finish(None)
    try: run(app)
    except Exception as e:
        import traceback; say('EXCEPTION:', traceback.format_exc())
    return finish(app)

def finish(app):
    if app and app.p.poll() is None: app.stop()
    shutil.copy2(BAK, INI); os.remove(BAK)
    say('ini put back from the copy; [test] no_device in the ini now: %s' % ini_get('test', 'no_device'))
    return 0

def acts(page):
    t = [s for s in page_texts(page) if s.startswith('Acts on:')]
    return t[0] if t else '-'

def run(app):
    say('title at start: "%s"' % title(app.h)[:200])
    cur = app.tab_click(1)
    page = u32.GetDlgItem(app.tab, 0x5CFA)
    say('Frame Averaging tab selected: %s; page %s' % (cur == 1, 'found' if page else 'NOT FOUND'))
    say('ACI on at start (ini [aci] enabled=1): %s' % acts(page))
    for s in page_texts(page): say('   text:', s[:200])
    app.shot('fa_tab_aci_on_start')
    combo = byid(page, 3020)
    names = {0: 'off', 1: 'trad1', 2: 'trad2', 3: 'trad3', 4: 'adaptive'}
    for sel in (3, 4, 1, 0, 4):
        p0 = log_size()
        u32.SendMessageW(combo, CB_SETCURSEL, sel, 0)
        u32.SendMessageW(page, WM_COMMAND, (CBN_SELCHANGE << 16) | 3020, combo)
        v = wait_ini('aci_fa', 'mode', names[sel])
        time.sleep(0.4)
        vis = {i: bool(u32.IsWindowVisible(byid(page, i))) and bool(u32.IsWindowEnabled(byid(page, i))) for i in (3021, 3022, 3023, 3002)}
        say('ACI FA mode list -> %s: ini [aci_fa] mode=%s (%s); sliders active %s, motion map button %s; title "%s"' % (names[sel], v, 'OK' if v == names[sel] else 'FAILED',
            [vis[3021], vis[3022], vis[3023]], vis[3002], re.sub(r'\s+', ' ', title(app.h))[:150]))
        say('   message lines: %s' % app.msgline()[-2:])
        if sel == 3: app.shot('fa_tab_aci_trad3')
    # sliders (Adaptive): several steps, then the end of the drag
    for sid, key, pos, want in ((3021, 'tau_adaptive_s', 35, '0.35'), (3022, 'thr_adaptive_db', 400, '4'), (3023, 'win_adaptive_mm', 30, '1.5')):
        s = byid(page, sid)
        lo, hi = u32.SendMessageW(s, TBM_GETRANGEMIN, 0, 0), u32.SendMessageW(s, TBM_GETRANGEMAX, 0, 0)
        p0 = log_size()
        start = u32.SendMessageW(s, TBM_GETPOS, 0, 0)
        for q in range(start, pos, 1 if pos > start else -1):
            u32.SendMessageW(s, TBM_SETPOS, 1, q); u32.SendMessageW(page, WM_HSCROLL, (q << 16) | TB_THUMBTRACK, s)
        u32.SendMessageW(s, TBM_SETPOS, 1, pos); u32.SendMessageW(page, WM_HSCROLL, (pos << 16) | TB_THUMBTRACK, s)
        u32.SendMessageW(page, WM_HSCROLL, TB_ENDTRACK, s)
        v = wait_ini('aci_fa', key, want)
        time.sleep(0.8)
        lines = [l for l in re.findall(r'.*\[FA\].*', log_tail(p0)) if 'slider' in l.lower() or key.split('_')[0] in l]
        say('slider %d (%d..%d): %d -> %d (%d steps): ini [aci_fa] %s=%s (%s); log lines with [FA] after the drag: %d' % (sid, lo, hi, start, pos, abs(pos - start), key, v,
            'OK' if v == want else 'FAILED', len(lines)))
        for l in lines[:3]: say('   log:', l.strip()[:260])
    time.sleep(1.0)
    say('status line of the tab: %s' % [s[:200] for s in page_texts(page) if s.startswith(('Adaptive', 'Traditional', 'Off', 'waiting', 'ACI', 'No'))][:3])
    app.shot('fa_tab_aci_adaptive')
    # Shift+F2 with ACI on (real keys, window in the foreground)
    p0 = log_size()
    fg = app.front()
    if fg:     # real keys only when the window is in the foreground (else they would go to another program)
        u32.keybd_event(VK_SHIFT, 0, 0, 0); u32.keybd_event(VK_F2, 0, 0, 0); time.sleep(0.05); u32.keybd_event(VK_F2, 0, 2, 0); u32.keybd_event(VK_SHIFT, 0, 2, 0)
    else:      # no foreground for this session: the test message (the key with Shift held in the UI thread)
        u32.SendMessageW(app.h, WM_SC_KEY, VK_F2, 0x5348)
    time.sleep(1.0)
    l = re.findall(r'.*\[FA\] \[Shift\+F2\].*', log_tail(p0))
    say('Shift+F2 with ACI on (foreground %s): %s; [fa] on in ini: %s; title "%s"' % (fg, l[0].strip()[:220] if l else 'NO LOG LINE', ini_get('fa', 'on'), re.sub(r'\s+', ' ', title(app.h))[:120]))
    say('   message lines: %s' % app.msgline()[-2:])
    app.shot('win_shift_f2_aci_on')
    # F2: ACI off -> the tab acts on the native picture
    app.key(VK_F2); time.sleep(1.2)
    say('F2 (ACI off): %s; title "%s"' % (acts(page), re.sub(r'\s+', ' ', title(app.h))[:150]))
    for s in page_texts(page): say('   text:', s[:200])
    say('   message lines: %s' % app.msgline()[-2:])
    app.shot('fa_tab_native')
    app.shot('win_after_f2_off')
    chk = byid(page, 3001)
    p0 = log_size()
    u32.PostMessageW(chk, BM_CLICK, 0, 0); time.sleep(1.2)
    say('native FA checkbox clicked: checked %d, ini [fa] on=%s; title "%s"' % (u32.SendMessageW(chk, BM_GETCHECK, 0, 0), wait_ini('fa', 'on', '1', 2), re.sub(r'\s+', ' ', title(app.h))[:150]))
    say('   message lines: %s' % app.msgline()[-2:])
    app.shot('win_after_fa_native')
    u32.PostMessageW(chk, BM_CLICK, 0, 0); time.sleep(1.0)
    app.key(VK_F2); time.sleep(1.2)
    say('F2 again (ACI on): %s' % acts(page))
    app.shot('win_after_f2_on')
    # Compound tab: Compound (rolling); ACI tab: LCC
    def find_btn(prefix):
        for h in kids(app.h):
            if not u32.IsWindowVisible(h): continue
            cls = ctypes.create_unicode_buffer(64); u32.GetClassNameW(h, cls, 64)
            if cls.value == 'Button' and title(h).startswith(prefix): return h
        return None
    for pid, prefix, nm in ((0x5CEF, 'Compound (rolling)', 'compound'), (0x5CED, 'LCC', 'lcc')):
        ti = app.select_page(pid=pid)
        h = find_btn(prefix)
        say('%s: tab %d, checkbox %s' % (nm, ti, 'found' if h else 'NOT FOUND'))
        if not h: continue
        u32.PostMessageW(h, BM_CLICK, 0, 0); time.sleep(1.2)
        say('%s clicked ("%s"): title "%s"' % (nm, title(h)[:40], re.sub(r'\s+', ' ', title(app.h))[:150]))
        say('   message lines: %s' % app.msgline()[-2:])
        app.shot('win_after_%s' % nm)
        u32.PostMessageW(h, BM_CLICK, 0, 0); time.sleep(1.0)
    # error: bad ini value + F9
    ini_set('display', 'messages', 'bogus')
    app.key(VK_F9); time.sleep(1.5)
    say('F9 with [display] messages=bogus: title "%s"' % re.sub(r'\s+', ' ', title(app.h))[:200])
    say('   message lines: %s' % app.msgline()[-2:])
    app.shot('win_after_error')
    ini_set('display', 'messages', 'status')
    app.key(VK_F9); time.sleep(1.5)
    # Settings tab: the line of the computer
    ti = app.select_page(text='Computer:')
    found = False
    for h in kids(app.h):
        if u32.IsWindowVisible(h) and title(h).startswith('Computer:'):
            say('Settings tab (%d): %s' % (ti, re.sub(r'\s+', ' ', title(h))[:400])); found = True
    if found: app.shot('settings_tab')
    else:
        say('Settings line "Computer:" NOT FOUND (tab %d)' % ti)
        for h in kids(app.h):
            t = title(h)
            if t.startswith(('Computer', 'Image output', 'in use')): say('   control "%s" visible %d parent text "%s"' % (t[:200], u32.IsWindowVisible(h), title(u32.GetParent(h))[:40]))
    t = log_tail(0)
    for l in re.findall(r'.*\[SYS\].*', t)[:2]: say('log:', l.strip()[:400])
    app.stop()

sys.exit(main())
