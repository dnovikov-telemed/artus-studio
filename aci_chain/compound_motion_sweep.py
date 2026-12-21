# sweep of gate_snr_db (block level): rest - fraction of moving blocks outside noise; vivo - mean M outside noise, share of noise blocks
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
noise = cm.load_noise(cm.NOISE_FILE)
recs = {'rest': cm.load_rf5(r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin'),
        'vivo': cm.load_rf5(r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin')}
for snr in [float(x) for x in (sys.argv[1:] or ['6', '10', '14', '16', '18', '20'])]:
    line = 'snr_db %4.1f:' % snr
    for name, fr in recs.items():
        stats = []
        lastnz = None
        def cb(o):
            global lastnz
            inf = o['info']
            if inf is None: return
            if inf['key'] == 0: lastnz = inf['noise']
            if lastnz is None: return
            M = o['M']; ok = ~lastnz
            stats.append(((M[ok] > 0.1).mean() if ok.any() else 0.0, M[ok].mean() if ok.any() else 0.0, lastnz.mean(), (inf['m_raw'][~inf['noise']] > 0.1).mean()))
        cm.run(fr, cm.DZ, cm.OFFSETS, noise=noise, gate_p={'snr_db': snr}, keep=set(), cb=cb)
        s = np.array(stats)
        if name == 'rest':
            line += '  REST blocks M>0.1 outside noise max %5.2f %% mean %5.2f %% (raw m>0.1 %5.2f %%), noise blocks %4.1f %%;' % (100 * s[:, 0].max(), 100 * s[:, 0].mean(), 100 * s[:, 3].mean(), 100 * s[:, 2].mean())
        else:
            line += '  VIVO mean M outside noise min %.3f mean %.3f (last 9: %.3f), noise blocks %4.1f %%' % (s[:, 1].min(), s[:, 1].mean(), s[-9:, 1].mean(), 100 * s[:, 2].mean())
    print(line, flush=True)
