# eol_check.py <files...>: counts CRLF / bare LF / CR CR LF line endings (mixed endings after edits)
import sys
for f in sys.argv[1:]:
    d = open(f, 'rb').read()
    crlf = d.count(b'\r\n'); lf = d.count(b'\n') - crlf; rr = d.count(b'\r\r\n')
    print('%s: CRLF %d, bare LF %d, CR CR LF %d' % (f, crlf, lf, rr))
