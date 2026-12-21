# crlf_ascii.py <files...>: bare LF -> CRLF (CRLF kept, no CR CR LF), then reports non-ASCII bytes and the line endings.
# 22.12d (TASK_artus_studio_compound_panel.md): new files written by the editor with LF; the project keeps CRLF and pure ASCII.
import sys
for f in sys.argv[1:]:
    d = open(f, 'rb').read()
    n = d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    if n != d:
        open(f, 'wb').write(n)
    bad = [i for i, c in enumerate(n) if c > 127]
    crlf = n.count(b'\r\n'); lf = n.count(b'\n') - crlf; rr = n.count(b'\r\r\n')
    print('%s: %s; CRLF %d, bare LF %d, CR CR LF %d, non-ASCII bytes %d%s' % (
        f, 'converted' if n != d else 'unchanged', crlf, lf, rr, len(bad),
        (' first at line %d' % (n[:bad[0]].count(b'\n') + 1)) if bad else ''))
