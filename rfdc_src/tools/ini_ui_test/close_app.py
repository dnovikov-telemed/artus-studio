# close_app.py - closes running ArtUsStudio.exe windows normally (SC_CLOSE), as after a failed test step
import ctypes, ctypes.wintypes as W, subprocess, time
u32 = ctypes.WinDLL('user32')
out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq ArtUsStudio.exe', '/FO', 'CSV', '/NH'], capture_output=True, text=True).stdout
pids = [int(l.split('","')[1]) for l in out.strip().splitlines() if 'ArtUs' in l]
res = []
@ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
def cb(h, l):
    p = W.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
    if p.value in pids and u32.IsWindowVisible(h): res.append(h)
    return True
u32.EnumWindows(cb, 0)
for h in res: u32.PostMessageW(h, 0x112, 0xF060, 0)
time.sleep(5)
print('pids', pids, 'closed;', subprocess.run(['tasklist', '/FI', 'IMAGENAME eq ArtUsStudio.exe', '/NH'], capture_output=True, text=True).stdout.strip())
