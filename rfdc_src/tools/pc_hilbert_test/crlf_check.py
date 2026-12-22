import sys, glob
files = sys.argv[1:]
for f in files:
    b = open(f, 'rb').read()
    crlf = b.count(b'\r\n')
    lf = b.count(b'\n') - crlf
    rr = b.count(b'\r\r')
    print(f"{f}: CRLF {crlf}, bare LF {lf}, CRCR {rr}")
