# mp4_info.py <file.mp4>: duration (mvhd), video track timescale / duration (mdhd) and sample count (stsz) - no ffprobe on this computer
import struct, sys
d = open(sys.argv[1], 'rb').read()
def boxes(a, b):
    while a + 8 <= b:
        sz, t = struct.unpack('>I4s', d[a:a + 8]); h = 8
        if sz == 1: sz = struct.unpack('>Q', d[a + 8:a + 16])[0]; h = 16
        if sz == 0: sz = b - a
        yield t.decode('latin1'), a + h, a + sz
        a += sz
def walk(a, b, path=''):
    for t, s, e in boxes(a, b):
        p = path + '/' + t
        if t == 'mvhd':
            v = d[s]; ts, du = (struct.unpack('>II', d[s + 12:s + 20]) if v == 0 else struct.unpack('>IQ', d[s + 20:s + 32]))
            print('%s: duration %.3f s (timescale %d)' % (p, du / ts, ts))
        elif t == 'mdhd':
            v = d[s]; ts, du = (struct.unpack('>II', d[s + 12:s + 20]) if v == 0 else struct.unpack('>IQ', d[s + 20:s + 32]))
            print('%s: track duration %.3f s (timescale %d)' % (p, du / ts, ts))
        elif t == 'stsz':
            n = struct.unpack('>I', d[s + 8:s + 12])[0]; print('%s: samples %d' % (p, n))
        elif t in ('moov', 'trak', 'mdia', 'minf', 'stbl'):
            walk(s, e, p)
walk(0, len(d))
