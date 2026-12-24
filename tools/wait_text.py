# wait until a text file contains a string (inbox sessions: no sleep / shell loops); usage: py wait_text.py <file> <text> [max seconds]
import sys, time, os
fn, txt = sys.argv[1], sys.argv[2]
tmax = float(sys.argv[3]) if len(sys.argv) > 3 else 540
t0 = time.time()
while time.time() - t0 < tmax:
    if os.path.exists(fn):
        with open(fn, 'r', errors='replace') as f:
            if txt in f.read():
                print('found after %.0f s' % (time.time() - t0)); sys.exit(0)
    time.sleep(5)
print('not found after %.0f s' % tmax); sys.exit(1)
