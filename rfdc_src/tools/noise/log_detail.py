# TASK_artus_studio_noise.md, item 3: where the Detail DR of the ACI chain changed in sc_interp.log (25.12 session)
# py log_detail.py <log> [from_line] -> every line where "Detail DR <v> dB" changes, the density / LCC slider / ini lines around
import re, sys
fn = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\rfdc_src\x64\Release\sc_interp.log'
lines = open(fn, 'rb').read().decode('utf-8', 'replace').splitlines()
rx = re.compile(r'Detail DR (\d+(?:\.\d+)?) dB')
prev = None
for i, ln in enumerate(lines, 1):
    m = rx.search(ln)
    keyish = ('[LCC]' in ln or '[lcc' in ln.lower() or 'line density' in ln or 'detail_dr' in ln or 'Detail DR' in ln and 'slider' in ln.lower() or '[F9]' in ln and 'lcc' in ln.lower())
    if m:
        v = m.group(1)
        if v != prev:
            print('%6d CHANGE %s -> %s: %s' % (i, prev, v, ln[:260]))
            prev = v
        elif keyish and 'line density' not in ln:
            print('%6d        %s' % (i, ln[:260]))
    elif keyish:
        print('%6d   (no value) %s' % (i, ln[:260]))
