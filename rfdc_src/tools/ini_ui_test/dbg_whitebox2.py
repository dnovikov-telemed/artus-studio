# dbg_whitebox2.py - diagnostics (16.12 layer 3): "Scan Mode:" group box white - who paints it
import sys, os, time, ctypes, ctypes.wintypes as W
sys.argv = ['x', 'dbg', r'C:\Users\SurfaceLaptop User\AppData\Local\Temp\claude\s\333511391449\scratchpad\dbg3']
exec(open(r'C:\rx\rfdc_src\tools\ini_ui_test\ini_ui_test.py', encoding='utf-8').read().split("step = sys.argv[1]")[0])
app = App().start()
allw = []
@ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
def cb(h, l): allw.append(h); return True
u32.EnumChildWindows(app.h, cb, 0)
g = [h for h in allw if title(h) == 'Scan Mode:'][0]
app.shot_pw(os.path.join(OUT, 'w0.png'))
u32.ShowWindow.argtypes = [W.HWND, ctypes.c_int]
u32.ShowWindow(g, 0); time.sleep(0.5)
u32.RedrawWindow(app.h, None, None, 0x0001 | 0x0004 | 0x0080 | 0x0100); time.sleep(0.5)
app.shot_pw(os.path.join(OUT, 'w1_hidden.png'))
u32.ShowWindow(g, 5); time.sleep(0.3)
u32.RedrawWindow(g, None, None, 0x0001 | 0x0004 | 0x0100); time.sleep(0.5)
app.shot_pw(os.path.join(OUT, 'w2_shown_redrawn.png'))
app.stop()
