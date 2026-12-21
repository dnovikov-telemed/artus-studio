# -*- coding: utf-8 -*-
"""bak_util.py - copies <file>.bak_<suffix> without overwriting existing ones (inbox mode: no cp).
  py tools\\bak_util.py <suffix> <file> [<file> ...]          - copy the current file
  py tools\\bak_util.py --head <suffix> <file> [<file> ...]   - copy the version from git HEAD (file already edited)
Bytes are copied as they are (line endings unchanged)."""
import os
import subprocess
import sys


def main(a):
    head = False
    if a and a[0] == '--head':
        head = True
        a = a[1:]
    if len(a) < 2:
        print(__doc__)
        return 2
    sfx, files = a[0], a[1:]
    rc = 0
    for f in files:
        dst = f + '.bak_' + sfx
        if os.path.exists(dst):
            print('exists, not overwritten:', dst)
            continue
        if head:
            root = subprocess.run(['git', '-C', os.path.dirname(os.path.abspath(f)), 'rev-parse', '--show-toplevel'],
                                  capture_output=True, text=True).stdout.strip()
            rel = os.path.relpath(os.path.abspath(f), root).replace('\\', '/')
            r = subprocess.run(['git', '-C', root, 'show', 'HEAD:' + rel], capture_output=True)
            if r.returncode:
                print('git show failed:', rel, r.stderr.decode(errors='replace').strip())
                rc = 1
                continue
            data = r.stdout
        else:
            with open(f, 'rb') as fh:
                data = fh.read()
        with open(dst, 'xb') as fh:
            fh.write(data)
        print('written:', dst, len(data), 'bytes', '(git HEAD)' if head else '')
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
