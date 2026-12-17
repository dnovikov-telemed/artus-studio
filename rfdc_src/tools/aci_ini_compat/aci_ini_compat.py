# aci_ini_compat.py - check (17.12.2026, TASK_artus_studio_aci_rename.md): an ini from before the ACI rename loads without loss
# and holds the new names after one start/exit of ArtUs Studio. The program runs in test mode ([test] no_device=1: no device, no scanning).
# Use: py -I aci_ini_compat.py <old ini> <output folder>
# Steps: keep the current sc_interp.ini aside -> old ini + [test] no_device=1 -> start/close (ini_ui_test.py shots) -> compare -> put the
# current ini back. The copy sc_interp.ini.before_aci_* made by the program is moved to the output folder (not deleted).
import os, sys, shutil, subprocess, glob, re, time
REL = r'C:\rx\rfdc_src\x64\Release'; INI = REL + r'\sc_interp.ini'
UI = r'C:\rx\rfdc_src\tools\ini_ui_test\ini_ui_test.py'

def parse(path):
    secs, cur = {}, None
    for l in open(path, 'rb').read().decode('utf-8', 'replace').splitlines():
        t = l.strip().lstrip('\ufeff')
        if not t or t[0] in ';#': continue
        if t.startswith('[') and ']' in t: cur = t[1:t.index(']')].strip().lower(); secs.setdefault(cur, {}); continue
        if cur is not None and '=' in t:
            k, v = t.split('=', 1); secs[cur].setdefault(k.strip().lower(), v.strip())
    return secs

def main():
    sys.stdout.reconfigure(encoding='utf-8')
    old, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    rep = []; say = lambda s: (print(s), rep.append(s))
    keep = os.path.join(out, 'sc_interp.ini.current_kept_aside')
    shutil.copy2(INI, keep)
    before = set(glob.glob(INI + '.before_aci_*'))
    fails = 0
    try:
        b = open(old, 'rb').read()
        nl = b'\r\n' if b'\r\n' in b else b'\n'
        open(INI, 'wb').write(b + (b'' if b.endswith(b'\n') else nl) + b'[test]' + nl + b'no_device=1' + nl)
        o = parse(old)
        say('old ini: %s; sections %s' % (old, ', '.join('[%s] %d keys' % (s, len(o[s])) for s in o if s in ('edan', 'edan_fa', 'aci', 'aci_fa'))))
        env = dict(os.environ, SC_NEED_NO_DEVICE='1', PYTHONIOENCODING='utf-8')
        r = subprocess.run([sys.executable, UI, 'shots', out, 'oldini'], env=env, capture_output=True, text=True, encoding='utf-8', timeout=200)
        for l in r.stdout.splitlines():
            if l.startswith(('test mode', 'started', 'closed')): say('  ' + l)
        n = parse(INI)
        for so, sn in (('edan', 'aci'), ('edan_fa', 'aci_fa')):
            if so in n: say('FAIL: section [%s] still present' % so); fails += 1
            if sn not in n: say('FAIL: section [%s] missing' % sn); fails += 1; continue
            lost = []; diff = []
            for k, v in o.get(so, {}).items():
                kn = 'reference_raster' if (so == 'edan' and k == 'edan_raster') else k
                if kn not in n[sn]: lost.append(k)
                elif n[sn][kn] != v: diff.append('%s: %s -> %s' % (k, v, n[sn][kn]))
            added = sorted(set(n[sn]) - set('reference_raster' if k == 'edan_raster' else k for k in o.get(so, {})))
            say('[%s] -> [%s]: %d keys; lost %d %s; values changed %d %s; keys added by the program %s' % (so, sn, len(o.get(so, {})), len(lost), lost, len(diff), diff, added or '-'))
            fails += len(lost) + len(diff)
        if 'edan_raster' in n.get('aci', {}): say('FAIL: key edan_raster still in [aci]'); fails += 1
        other = [s for s in o if s not in ('edan', 'edan_fa', 'test')]
        od = ['[%s] %s: %s -> %s' % (s, k, v, n.get(s, {}).get(k)) for s in other for k, v in o[s].items() if n.get(s, {}).get(k) != v]
        say('other sections (%d): values changed %d %s' % (len(other), len(od), od[:10]))
        fails += len(od)
        new_copies = sorted(set(glob.glob(INI + '.before_aci_*')) - before)
        for c in new_copies:
            dst = os.path.join(out, os.path.basename(c)); shutil.move(c, dst)
            say('copy of the old ini made by the program: %s (moved to %s; equal to the old ini + [test]: %s)' % (os.path.basename(c), out,
                open(dst, 'rb').read() == b + (b'' if b.endswith(b'\n') else nl) + b'[test]' + nl + b'no_device=1' + nl))
        if not new_copies: say('FAIL: no copy sc_interp.ini.before_aci_* made'); fails += 1
        logs = sorted(glob.glob(out + r'\sc_interp_shots_*.log'), key=os.path.getmtime)
        lg = open(logs[-1], encoding='utf-8', errors='replace').read() if logs else ''
        m = re.search(r'\[INI\] names before 17\.12[^\n]*', lg)
        say('log: ' + (m.group(0) if m else 'FAIL: no [INI] migration line')); fails += 0 if m else 1
        shutil.copy2(INI, os.path.join(out, 'sc_interp.ini.after_one_start'))
    finally:
        shutil.copy2(keep, INI)
        say('current sc_interp.ini put back: %s' % ('OK' if open(INI, 'rb').read() == open(keep, 'rb').read() else 'DIFFERENT'))
    say('RESULT: %s' % ('ALL OK' if fails == 0 else 'FAILURES %d' % fails))
    open(os.path.join(out, 'aci_ini_compat.txt'), 'w', encoding='utf-8').write('\n'.join(rep) + '\n')

main()
