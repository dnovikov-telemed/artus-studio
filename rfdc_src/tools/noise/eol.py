"""eol.py [--fix] <file> ... - line endings of CRLF sources: counts CRLF / lone LF / CR CR; --fix: all line ends -> CRLF"""
import sys
fix = '--fix' in sys.argv
for p in [a for a in sys.argv[1:] if a != '--fix']:
    d = open(p, 'rb').read()
    crlf = d.count(b'\r\n'); lf = d.count(b'\n') - crlf; rr = d.count(b'\r\r')
    print('%s: CRLF %d, lone LF %d, CR CR %d' % (p, crlf, lf, rr))
    if fix and (lf or rr):
        d = d.replace(b'\r\r\n', b'\r\n').replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        open(p, 'wb').write(d)
        print('   fixed -> CRLF %d' % d.count(b'\r\n'))
