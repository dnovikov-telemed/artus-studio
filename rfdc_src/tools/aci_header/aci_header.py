# aci_header.py - reader of <record>.header.json written by ArtUs Studio (17.12.2026, TASK_artus_studio_aci_rename.md).
# Recordings made before 17.12 use the names of the chain before the ACI rename; they are accepted here and mapped:
#   block "edan"    -> "aci"      (key "edan_raster" inside it -> "reference_raster")
#   block "edan_fa" -> "aci_fa"
#   device: "apodization" + "apodization_other_keys" -> "apodization_keys" (one list, none marked as active),
#           "apodization_in_use" missing -> "unknown"
# The file itself is never changed. What was mapped is listed in header["_compat"].
# Use:  py -I aci_header.py <file.header.json | folder> ...   (prints a short summary of each file)
import json, os, sys, glob

def normalize(h):
    notes = []
    for old, new in (('edan', 'aci'), ('edan_fa', 'aci_fa')):
        if old in h and new not in h:
            h[new] = h.pop(old); notes.append('block "%s" read as "%s"' % (old, new))
    a = h.get('aci')
    if isinstance(a, dict) and 'edan_raster' in a and 'reference_raster' not in a:
        a['reference_raster'] = a.pop('edan_raster'); notes.append('aci.edan_raster read as aci.reference_raster')
    d = h.get('device')
    if isinstance(d, dict) and 'apodization_keys' not in d and ('apodization' in d or 'apodization_other_keys' in d):
        keys = []
        if isinstance(d.get('apodization'), dict): keys.append(d['apodization'])
        keys += [k for k in d.get('apodization_other_keys') or [] if isinstance(k, dict)]
        d['apodization_keys'] = keys
        d.pop('apodization', None); d.pop('apodization_other_keys', None)
        notes.append('device.apodization + apodization_other_keys read as apodization_keys (%d keys, none active)' % len(keys))
    if isinstance(d, dict) and 'apodization_in_use' not in d:
        d['apodization_in_use'] = 'unknown'; notes.append('device.apodization_in_use missing -> "unknown"')
    h['_compat'] = notes
    return h

def load(path):
    with open(path, encoding='utf-8') as f:
        return normalize(json.load(f))

def summary(path):
    h = load(path); a = h.get('aci') or {}; d = h.get('device') or {}
    keys = ', '.join('%s (%s)' % (k.get('registry_key'), os.path.basename(str(k.get('file', '')).replace('\\', '/'))) for k in d.get('apodization_keys', []))
    return ('%s\n  aci: enabled %s, gain %s, dr %s, reference_raster %s | aci_fa: %s | lcc: %s\n  apodization_keys: %s\n  apodization_in_use: %s\n  compatibility: %s'
            % (os.path.basename(path), a.get('enabled'), a.get('gain'), a.get('dr'), a.get('reference_raster'),
               (h.get('aci_fa') or {}).get('mode', '-'), 'yes' if 'lcc' in h else 'no', keys or '-', d.get('apodization_in_use'),
               '; '.join(h['_compat']) or 'new names, nothing mapped'))

if __name__ == '__main__':
    files = []
    for a in sys.argv[1:]:
        files += sorted(glob.glob(os.path.join(a, '*.header.json'))) if os.path.isdir(a) else [a]
    if not files: print('usage: py -I aci_header.py <file.header.json | folder> ...'); sys.exit(2)
    for f in files: print(summary(f))
