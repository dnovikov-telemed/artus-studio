"""crlf.py <file> - LF -> CRLF (batch files: cmd finds labels reliably only with CRLF)"""
import sys
p = sys.argv[1]
d = open(p, "rb").read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
open(p, "wb").write(d)
print("crlf:", p, len(d), "bytes")
