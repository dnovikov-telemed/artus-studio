# Exploration (TASK_artus_studio_tracking_contact.md): contact SNR per line on the records; correlation surface curvature at the peak.
# py trk_contact_explore.py snr | est <rec> [ax]
import numpy as np, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_trk as tr, contact as ct
noise = cm.load_noise(cm.NOISE_FILE)
AIR = [r'C:\rx\recordings\NOISE2\14.00.42_14-12-2026_L15-7H40-A5-noise_air_10MHz_F18_P0.bin',
       r'C:\rx\recordings\NOISE2\14.03.21_14-12-2026_L15-7H40-A5-noise_air_13MHz_F18_P0.bin']
what = sys.argv[1] if len(sys.argv) > 1 else 'snr'


def avg(fr, F):
    o = []
    for (P_, bx, th, t) in fr:
        S3 = P_.shape[0] // F
        o.append((P_[:S3 * F].reshape(S3, F, P_.shape[1]).astype(np.float64).mean(1).astype(np.float32), bx, th, t))
    return o


if what == 'snr':
    for name in ['neck', 'vivo', 'leeds'] + AIR:
        fr, z0 = tr.load_rec(name)
        meds = []; fr10 = []
        for (P, bx, th, t) in fr[:12]:
            s, mode = ct.line_snr(P, z0, cm.DZ, noise)
            meds.append(np.median(s)); fr10.append(np.mean(s > 10))
        print('%-12s S %d z0 %.1f: median SNR %.1f..%.1f dB, lines > 10 dB %.2f..%.2f, line min %.1f, max %.1f' % (
            os.path.basename(name)[:12], fr[0][0].shape[0], z0, min(meds), max(meds), min(fr10), max(fr10), s.min(), s.max()))
        P3 = fr[0][0][:fr[0][0].shape[0] // 3 * 3].reshape(-1, 3, fr[0][0].shape[1]).mean(1)
        s3, _ = ct.line_snr(P3, z0 + cm.DZ, cm.DZ * 3, noise)
        print('             ax3: median %.1f' % np.median(s3), np.round(s3, 1))

if what in ('est', 'syn', 'air', 'half'):
    import trk_synth as ts
    F = 3
    if what == 'half':
        # py trk_contact_explore.py half <neck|vivo> [tpl_contact] [mc_min_corr_track]
        av = sys.argv; sys.argv = [av[0], 'diag_only']
        import trk_contact_checks as tc
        sys.argv = av
        subs =tc.SC['half_' + sys.argv[2]][0]()
        fr, z0, _ = ts.frames_of(subs, F)
        if len(sys.argv) > 3: tr.TPL_CONTACT = float(sys.argv[3])
        print('TPL_CONTACT %.2f' % tr.TPL_CONTACT)
    elif what == 'est':
        name = sys.argv[2]; F = int(sys.argv[3]) if len(sys.argv) > 3 else 3
        fr, z0 = tr.load_rec(name)
        if F > 1:
            fr = avg(fr, F); z0 = z0 + cm.DZ * (F - 1) / 2.0
    elif what == 'syn':
        kind, vx = sys.argv[2], float(sys.argv[3])
        subs = ts.layers(21, vx=vx, eps=float(sys.argv[4]) if len(sys.argv) > 4 else 0.1, speckle=(kind == 'speckle'))
        fr, z0, _ = ts.frames_of(subs, F)
    else:
        subs = ts.air_as_angles(sys.argv[2], 21, noise_add=len(sys.argv) > 3)
        fr, z0, _ = ts.frames_of(subs, F)
    tr.DIAG['no_output'] = 1
    rows = []
    def cb(o):
        e = o['est']
        if e is None: print('%3d key %4d no estimate, contact %d' % (o['idx'], o['key'], o['contact']['n'])); return
        print('%3d key %4d %-5s corr %.3f ok %d kx %.4f kz %.4f ratio %.2f latobs %d px0 %+.3f pz0 %+.3f jump %s run %d nb %.2f mc %s' % (
            o['idx'], o['key'], e['mode'], e['corr'], e['ok'], e['kx'], e['kz'], e['kx'] / max(e['kz'], 1e-9), e['latobs'],
            e['px'][0], e['pz'][0], '-' if e.get('jump') is None else '%.0f' % e['jump'], o['run'], o['beta'], o['mc']))
    t0 = time.time()
    res, st = tr.run(fr, cm.DZ * F, cm.OFFSETS, noise=noise, z0=z0, cb=cb, keep=set())
    print('time %.1f s' % (time.time() - t0))
