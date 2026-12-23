# backup copies <file>.bak_<tag> of files as they are in git HEAD (for files already being edited) or on disk
# py tools\bak_from_head.py <tag> <file relative to C:\rx> ...   (existing backups are not overwritten)
import os, subprocess, sys, shutil
tag = sys.argv[1]
for rel in sys.argv[2:]:
    src = os.path.join(r'C:\rx', rel)
    dst = src + '.bak_' + tag
    if os.path.exists(dst):
        print('exists', dst); continue
    r = subprocess.run(['git', '-C', r'C:\rx', 'show', 'HEAD:' + rel.replace('\\', '/')], capture_output=True)
    if r.returncode == 0:
        open(dst, 'wb').write(r.stdout); print('HEAD ->', dst, len(r.stdout))
    elif os.path.exists(src):
        shutil.copyfile(src, dst); print('disk ->', dst)
    else:
        print('missing', rel)
