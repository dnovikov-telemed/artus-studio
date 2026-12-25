# Scan of RF Data Control recordings (TASK_artus_studio_noise.md, item 5): frames, L x R, point, angles of the subframes.
# py rec_scan.py <file.bin> ...
import sys, struct, os
for fn in sys.argv[1:]:
    d = open(fn, 'rb').read()
    off = 6; n = 0; angs = []; geo = None
    while off + 52 <= len(d):
        A = struct.unpack_from('<13i', d, off); off += 52
        L, R, bits, P = A[7], A[8], A[10], max(1, A[12])
        if bits != 32 or L <= 0 or R <= 0: break
        pos = struct.unpack_from('<3i', d, off)
        off += 16 * R + 4 * L * R * P
        if off > len(d): break
        n += 1; angs.append(round(pos[2] / 1e6 * 57.29578, 1)); geo = (L, R, A[4], A[11], P)
    print('%s: %d frames, L x R %s, point %s, z0 %s, P %s; angles of the first 9: %s; set %s' % (os.path.basename(fn), n, geo and '%dx%d' % geo[:2], geo and geo[2], geo and geo[3], geo and geo[4], angs[:9], sorted(set(angs))))
