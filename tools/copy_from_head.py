r"""copy_from_head.py - copies files as they are in a git commit into a folder (bytes unchanged, no overwrite).
Usage: py tools\copy_from_head.py <commit> <dest dir> <repo-relative file> [<file> ...]
(inbox mode: cp of several files is not allowed; TASK_artus_studio_tracking_latency.md, reference 48bb952)"""
import os
import subprocess
import sys


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    commit, dest = sys.argv[1], sys.argv[2]
    os.makedirs(dest, exist_ok=True)
    for rel in sys.argv[3:]:
        out = os.path.join(dest, os.path.basename(rel))
        if os.path.exists(out):
            print("exists, kept:", out)
            continue
        data = subprocess.run(["git", "-C", "C:/rx", "show", commit + ":" + rel.replace("\\", "/")], capture_output=True, check=True).stdout
        with open(out, "wb") as f:
            f.write(data)
        print("written:", out, len(data), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
