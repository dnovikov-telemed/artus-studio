# title_check.py - (17.12) the ini migration notice is visible in the title bar. Old ini + [test] no_device=1 (no device, no scanning),
# start ArtUs Studio, read the title every 0.25 s for 16 s, close with WM_CLOSE, put the current ini back, move the program's copy aside.
# Use: py -I title_check.py <old ini> <output folder>
import os, sys, shutil, subprocess, glob, time, ctypes
from ctypes import wintypes
sys.stdout.reconfigure(encoding='utf-8')
REL = r'C:\rx\rfdc_src\x64\Release'; INI = REL + r'\sc_interp.ini'
old, out = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True)
u = ctypes.windll.user32
keep = os.path.join(out, 'sc_interp.ini.current_kept_aside_title'); shutil.copy2(INI, keep)
before = set(glob.glob(INI + '.before_aci_*'))
titles = []
try:
    b = open(old, 'rb').read(); nl = b'\r\n'
    open(INI, 'wb').write(b + b'[test]' + nl + b'no_device=1' + nl)
    p = subprocess.Popen([REL + r'\ArtUsStudio.exe'], cwd=REL, env=dict(os.environ, __COMPAT_LAYER='RunAsInvoker'))
    found = []
    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def cb(h, l):
        pid = wintypes.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(pid))
        if pid.value == p.pid and u.IsWindowVisible(h): found.append(h)
        return True
    t0 = time.time(); hw = None
    while time.time() - t0 < 16:
        if hw is None:
            found.clear(); u.EnumWindows(cb, 0); hw = found[0] if found else None
        if hw:
            buf = ctypes.create_unicode_buffer(1024); u.GetWindowTextW(hw, buf, 1024)
            if not titles or titles[-1][1] != buf.value: titles.append((round(time.time() - t0, 2), buf.value))
        time.sleep(0.25)
    if hw: u.PostMessageW(hw, 0x0010, 0, 0)
    p.wait(30)
    print('exit code', p.returncode)
finally:
    shutil.copy2(keep, INI)
    for c in sorted(set(glob.glob(INI + '.before_aci_*')) - before): shutil.move(c, os.path.join(out, os.path.basename(c)))
lines = ['%6.2f s  %s' % t for t in titles]
print('\n'.join(lines))
ok = any('ini: old names renamed' in t[1] for t in titles)
print('RESULT:', 'migration notice shown in the title' if ok else 'NOT SHOWN')
open(os.path.join(out, 'title_check.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\nRESULT: ' + ('shown' if ok else 'NOT SHOWN') + '\n')
