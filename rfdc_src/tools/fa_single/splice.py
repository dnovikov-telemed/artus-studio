# splice.py - TASK_artus_studio_fa_single.md: replace the text between two markers of a source file by the content of a block file.
# Bytes outside the block are kept; the block gets the line endings of the file (CRLF if the file has CRLF). No overwrite of a .bak.
#   py splice.py <file> <block file> <start marker> <end marker> [keep_end]
#   the start marker line is replaced too; the end marker is kept (not replaced)
import sys

def main(a):
    if len(a) < 4:
        print(__doc__ or 'usage'); return 2
    fn, blk, sm, em = a[0], a[1], a[2], a[3]
    # '@<file>': marker read from a UTF-8 file (Git Bash changes arguments that start with // or look like paths)
    if sm.startswith('@'): sm = open(sm[1:], encoding='utf-8').read().rstrip('\r\n')
    if em.startswith('@'): em = open(em[1:], encoding='utf-8').read().rstrip('\r\n')
    data = open(fn, 'rb').read()
    crlf = data.count(b'\r\n') * 2 > data.count(b'\n')
    s = data.find(sm.encode('utf-8'))
    if s < 0: print('start marker not found'); return 1
    if data.find(sm.encode('utf-8'), s + 1) >= 0: print('start marker not unique'); return 1
    e = data.find(em.encode('utf-8'), s)
    if e < 0: print('end marker not found'); return 1
    new = open(blk, 'rb').read().decode('utf-8').replace('\r\n', '\n')
    if crlf: new = new.replace('\n', '\r\n')
    nb = new.encode('utf-8')
    out = data[:s] + nb + data[e:]
    if b'\r\r' in out and b'\r\r' not in data: print('ERROR: \\r\\r would appear'); return 1
    open(fn, 'wb').write(out)
    print('replaced %d bytes by %d bytes in %s (crlf %s)' % (e - s, len(nb), fn, crlf))
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
