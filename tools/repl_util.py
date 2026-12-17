# repl_util.py: exact replacements tolerant to CRLF/LF (each 'old' must occur exactly once); new text gets the line ending found at the match
import re
def apply(path, reps, enc='utf-8'):
    raw = open(path, 'rb').read()
    bom = raw.startswith(b'\xef\xbb\xbf')
    t = (raw[3:] if bom else raw).decode('utf-8')
    for o, n in reps:
        pat = re.escape(o).replace('\\\n', '\r?\n').replace('\n', '\r?\n')
        ms = list(re.finditer(pat, t))
        if len(ms) != 1: raise SystemExit('%s: found %d: %r' % (path, len(ms), o[:70]))
        m = ms[0]; eol = '\r\n' if '\r\n' in m.group(0) else ('\n' if '\n' in m.group(0) else ('\r\n' if t.count('\r\n') * 2 > t.count('\n') else '\n'))
        t = t[:m.start()] + n.replace('\r\n', '\n').replace('\n', eol) + t[m.end():]
    open(path, 'wb').write((b'\xef\xbb\xbf' if bom else b'') + t.encode('utf-8'))
