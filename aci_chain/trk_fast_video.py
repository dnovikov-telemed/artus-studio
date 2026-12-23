# TASK_artus_studio_tracking_fast.md, 4: neck record (HILB1 19.52.13, point 3 -> PC Hilbert shift 3, start depth 2 mm, 22.2 ms per subframe),
# 6 x slower: SDK pyramid | Tracking before (22.12d, compound_mc.py, start depth taken as 0 as the program did) | Tracking after
# (compound_trk.py, start depth from the header) -> results\tracking_fast\tracking_fast_neck_slow.mp4 + PNG of a fast and a slow moment.
# Gray: Gain 52, DR 68, no FA / LCC, row offsets of the absolute depth; shown at 0.08 mm per pixel, depth axis from the start depth.
import sys, os
import numpy as np
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_mc as mc, compound_trk as tr
OUT = r'C:\rx\results\tracking_fast'
os.makedirs(OUT, exist_ok=True)
outb = os.path.join(OUT, 'tracking_fast_neck_slow')
GAIN, DR, PXV = 52.0, 68.0, 0.08
SLOW = 6
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
fr, z0 = tr.load_rec('neck')
S, B = fr[0][0].shape
dt = fr[1][3] - fr[0][3]
off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN, z0=z0)
keep = set(range(len(fr)))
r_sdk = tr.run(fr, cm.DZ, cm.OFFSETS, 'sdk_pyramid', 'center', 1.0, off_x=off[0], off_g=off[1], dr=DR, noise=noise, z0=z0, mc=dict(motion_comp=0), keep=keep)[0]
r_old = mc.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], dr=DR, noise=noise, keep=keep, mc=dict(motion_comp=1))[0]
r_new = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], dr=DR, noise=noise, z0=z0, mc=dict(motion_comp=1), keep=keep)[0]
bx0 = np.asarray(fr[0][1], np.float64); step = (bx0[-1] - bx0[0]) / (B - 1)
zg = np.arange(0, S * cm.DZ, PXV); xg = np.arange(0, (B - 1) * step, PXV)
ci = zg / cm.DZ; cj = xg / step
CI, CJ = np.meshgrid(ci, cj, indexing='ij')
ox = np.interp(ci, np.arange(S), off[0])[:, None]


def gray(L):
    Lg = nd.map_coordinates(L.astype(np.float64), [CI, CJ], order=1, mode='nearest')
    return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)


idx = [i for i in range(len(fr)) if r_new[i] is not None and r_old[i] is not None and r_sdk[i] is not None]
panels = []
for i in idx:
    e = r_new[i].get('est') or {}
    sp = e.get('s', 0.0) / e.get('dt', 1.0) if e else 0.0
    panels.append(([gray(r_sdk[i]['Lo']), gray(r_old[i]['Lo']), gray(r_new[i]['Lo'])], i, sp, r_new[i]['mc']))
h, w = panels[0][0][0].shape
GAP, HEAD = 8, 46
W = (3 * w + 2 * GAP + 15) // 16 * 16
H = (h + HEAD + 15) // 16 * 16
titles = ['SDK pyramid', 'Tracking before (22.12d)', 'Tracking after (23.12)']
from PySide6.QtGui import QImage, QPainter, QColor, QFont, QGuiApplication
from PySide6.QtCore import QUrl, QTimer, QSize
app = QGuiApplication.instance() or QGuiApplication(sys.argv)


def frame_img(p, n, nall):
    img = QImage(W, H, QImage.Format.Format_RGB888); img.fill(QColor(0, 0, 0))
    qp = QPainter(img)
    for c in range(3):
        arr = np.ascontiguousarray(np.stack([p[0][c]] * 3, -1))
        qi = QImage(arr.data, w, h, 3 * w, QImage.Format.Format_RGB888)
        qp.drawImage(c * (w + GAP), HEAD, qi.copy())
        qp.setPen(QColor(255, 255, 255)); qp.setFont(QFont('Arial', 11))
        qp.drawText(c * (w + GAP) + 4, 18, titles[c])
    qp.setFont(QFont('Arial', 9)); qp.setPen(QColor(200, 200, 200))
    qp.drawText(4, 38, 'neck HILB1 19.52.13, subframe %d (%d/%d), %dx slower (%.0f ms per output), speed %.0f mm/s, %s; depth %.0f..%.0f mm, Gain 52, DR 68, no FA / LCC'
                % (p[1], n + 1, nall, SLOW, dt * 1000 * SLOW, p[2], 'compensated' if p[3] is True else 'not compensated', z0, z0 + h * PXV))
    qp.end()
    return img


from PIL import Image
def to_pil(img):
    im = img.convertToFormat(QImage.Format.Format_RGB888)
    b = np.frombuffer(im.constBits(), np.uint8, count=im.sizeInBytes()).reshape(H, im.bytesPerLine())[:, :3 * W].reshape(H, W, 3).copy()
    return Image.fromarray(b)
fast = max(range(len(panels)), key=lambda n: panels[n][2]); slow = min((n for n in range(len(panels)) if panels[n][3] is True), key=lambda n: panels[n][2])
to_pil(frame_img(panels[fast], fast, len(panels))).save(outb + '_fast.png')
to_pil(frame_img(panels[slow], slow, len(panels))).save(outb + '_slow.png')
print('png: fast subframe %d (%.0f mm/s), slow subframe %d (%.0f mm/s)' % (panels[fast][1], panels[fast][2], panels[slow][1], panels[slow][2]))
period_us = int(dt * 1e6 * SLOW)
seq = [p for _ in range(3) for p in panels]
from PySide6.QtMultimedia import QMediaCaptureSession, QMediaRecorder, QVideoFrameInput, QVideoFrame, QMediaFormat
vin = QVideoFrameInput()
sess = QMediaCaptureSession(); sess.setVideoFrameInput(vin)
rec = QMediaRecorder(); sess.setRecorder(rec)
mf = QMediaFormat(QMediaFormat.FileFormat.MPEG4); mf.setVideoCodec(QMediaFormat.VideoCodec.H264)
rec.setMediaFormat(mf); rec.setQuality(QMediaRecorder.Quality.VeryHighQuality)
rec.setVideoResolution(QSize(W, H)); rec.setVideoFrameRate(1e6 / period_us)
rec.setOutputLocation(QUrl.fromLocalFile(os.path.abspath(outb + '.mp4')))
state = {'n': 0, 'err': None, 'done': False}
imgs = [frame_img(p, n % len(panels), len(panels)).convertToFormat(QImage.Format.Format_ARGB32) for n, p in enumerate(seq)]


def push():
    while state['n'] < len(imgs):
        f = QVideoFrame(imgs[state['n']])
        f.setStartTime(state['n'] * period_us); f.setEndTime((state['n'] + 1) * period_us)
        if not vin.sendVideoFrame(f): return
        state['n'] += 1
    rec.stop()


def on_err(e, s):
    state['err'] = '%s %s' % (e, s); print('recorder error:', e, s); app.quit()


def on_state(s):
    if s == QMediaRecorder.RecorderState.RecordingState: QTimer.singleShot(0, push)
    if s == QMediaRecorder.RecorderState.StoppedState and state['n'] >= len(imgs): state['done'] = True; app.quit()


vin.readyToSendVideoFrame.connect(push)
rec.errorOccurred.connect(on_err)
rec.recorderStateChanged.connect(on_state)
rec.record()
retry = QTimer(); retry.timeout.connect(lambda: push() if state['n'] < len(imgs) and rec.recorderState() == QMediaRecorder.RecorderState.RecordingState else None); retry.start(50)
QTimer.singleShot(90000, app.quit)
app.exec()
ok = state['done'] and os.path.exists(outb + '.mp4') and os.path.getsize(outb + '.mp4') > 0
print('mp4:', outb + '.mp4', 'frames sent', state['n'], 'of', len(imgs), 'size', os.path.getsize(outb + '.mp4') if os.path.exists(outb + '.mp4') else 0, 'OK' if ok else 'FAILED', state['err'] or '')
sys.exit(0 if ok else 1)
