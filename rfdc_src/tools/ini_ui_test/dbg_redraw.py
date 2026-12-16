# dbg_redraw.py - diagnostics (15.12d part B): Edan tab snapshot before / after RedrawWindow of the page from outside
import sys, os, time, ctypes
sys.argv = ['x', 'dbg', r'C:\Users\SurfaceLaptop User\AppData\Local\Temp\claude\s\333511391449\scratchpad\dbg']
exec(open(r'C:\rx\rfdc_src\tools\ini_ui_test\ini_ui_test.py', encoding='utf-8').read().split("step = sys.argv[1]")[0])
app = App().start()
app.tab_click(2)
app.shot_pw(os.path.join(OUT, 'r0.png'))
u32.RedrawWindow(app.page, None, None, 0x0001 | 0x0004 | 0x0080 | 0x0100)   # INVALIDATE | ERASE | ALLCHILDREN | UPDATENOW
time.sleep(0.5)
app.shot_pw(os.path.join(OUT, 'r1.png'))
s = u32.GetDlgItem(app.page, 3104)
print('gain slider', s, 'visible', u32.IsWindowVisible(s))
app.stop()
