# dbg_whitebox.py - diagnostics (16.12 rfwin_ui3 layer 3): which windows lie under the white "Scan Mode:" / "Cine" boxes
import sys, os, time, ctypes, ctypes.wintypes as W
sys.argv = ['x', 'dbg', r'C:\Users\SurfaceLaptop User\AppData\Local\Temp\claude\s\333511391449\scratchpad\dbg3']
exec(open(r'C:\rx\rfdc_src\tools\ini_ui_test\ini_ui_test.py', encoding='utf-8').read().split("step = sys.argv[1]")[0])
app = App().start()
u32.GetParent.restype = W.HWND; u32.GetParent.argtypes = [W.HWND]
allw = []
@ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
def cb(h, l): allw.append(h); return True
u32.EnumChildWindows(app.h, cb, 0)
wr = W.RECT(); u32.GetWindowRect(app.h, ctypes.byref(wr))
for h in allw:
    r = W.RECT(); u32.GetWindowRect(h, ctypes.byref(r))
    x, y = r.left - wr.left, r.top - wr.top
    if y > 900 and x < 1900:
        c = ctypes.create_unicode_buffer(64); u32.GetClassNameW(h, c, 64)
        st = u32.GetWindowLongW(h, -16); ex = u32.GetWindowLongW(h, -20)
        say('%08x parent %08x %-16s style %08x ex %08x vis %d en %d  %4d,%4d %4dx%-4d "%s"' % (h or 0, u32.GetParent(h) or 0, c.value, st & 0xffffffff, ex & 0xffffffff, u32.IsWindowVisible(h), u32.IsWindowEnabled(h), x, y, r.right - r.left, r.bottom - r.top, title(h)[:40]))
app.stop()
