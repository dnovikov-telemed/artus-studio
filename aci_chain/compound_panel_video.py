# TASK_artus_studio_compound_panel.md, check 4: half-speed video of the in vivo record, 4 panels
# SDK | Sharp | Smooth | Tracking, from the arrays of compound_mc_check.py
# (frames_vivo\NN.npy: uint8 display gray [4][z][x] on the 0.04 mm grid, Gain 52, DR 68, no FA / LCC:
#  sdk_pyramid + center (motion_comp 0) | pyramid_db + center (0) | pyramid_db + center gate_max 0.6 (0) | pyramid_db + center, motion_comp 1).
# Shown at 0.08 mm per pixel (2 x 2 mean) so that 4 panels fit the H.264 width; one output per 72 ms (subframes 36 ms apart).
# mp4 through PySide6 QtMultimedia (as compound_rules_video.py), plus <out>_mid.png (middle frame) and a GIF.
# py compound_panel_video.py <frames dir> <out base path without extension> [repeats]
import sys, os, glob
import numpy as np

src, outb = sys.argv[1], sys.argv[2]
rep = int(sys.argv[3]) if len(sys.argv) > 3 else 3
files = sorted(glob.glob(os.path.join(src, '*.npy')))
arrs = [np.load(f) for f in files]
idx = [int(os.path.basename(f)[:2]) for f in files]
PX, DS = 0.04, 2


def down(g):
    h, w = g.shape[0] // DS * DS, g.shape[1] // DS * DS
    return np.round(g[:h, :w].astype(np.float32).reshape(h // DS, DS, w // DS, DS).mean(axis=(1, 3))).astype(np.uint8)


panels = [([np.stack([down(a[c])] * 3, -1) for c in range(4)], k) for a, k in zip(arrs, idx)]
h, w = panels[0][0][0].shape[:2]
GAP, HEAD = 8, 44
W = 4 * w + 3 * GAP; W = (W + 15) // 16 * 16
H = h + HEAD; H = (H + 15) // 16 * 16
titles = ['SDK (sdk pyramid)', 'Sharp (pyramid dB, center)', 'Smooth (gate max 0.6)', 'Tracking (motion compensation)']

from PySide6.QtGui import QImage, QPainter, QColor, QFont, QGuiApplication
from PySide6.QtCore import QUrl, QTimer, QSize
app = QGuiApplication.instance() or QGuiApplication(sys.argv)


def frame_img(p, n, nall):
    img = QImage(W, H, QImage.Format.Format_RGB888); img.fill(QColor(0, 0, 0))
    qp = QPainter(img)
    for c in range(4):
        arr = np.ascontiguousarray(p[0][c])
        qi = QImage(arr.data, w, h, 3 * w, QImage.Format.Format_RGB888)
        qp.drawImage(c * (w + GAP), HEAD, qi)
        qp.setPen(QColor(255, 255, 255)); qp.setFont(QFont('Arial', 11))
        qp.drawText(c * (w + GAP) + 4, 18, titles[c])
    qp.setFont(QFont('Arial', 9)); qp.setPen(QColor(200, 200, 200))
    qp.drawText(4, 38, 'in vivo COMP1 20.01.41, subframe %d (%d/%d), half speed (72 ms per output), Gain 52, DR 68, no FA / LCC, %.1f x %.1f mm'
                % (p[1], n + 1, nall, h * DS * PX, w * DS * PX))
    qp.end()
    return img


from PIL import Image
pil = []
for n, p in enumerate(panels):
    im = frame_img(p, n, len(panels)).convertToFormat(QImage.Format.Format_RGB888)
    b = np.frombuffer(im.constBits(), np.uint8, count=im.sizeInBytes()).reshape(H, im.bytesPerLine())[:, :3 * W].reshape(H, W, 3).copy()
    pil.append(Image.fromarray(b))
pil[0].save(outb + '.gif', save_all=True, append_images=pil[1:], duration=72, loop=0)
pil[len(pil) // 2].save(outb + '_mid.png')
print('gif:', outb + '.gif', len(pil), 'frames', W, 'x', H, '; mid png:', outb + '_mid.png', '(subframe %d)' % panels[len(pil) // 2][1])

seq = [p for _ in range(rep) for p in panels]
try:
    from PySide6.QtMultimedia import QMediaCaptureSession, QMediaRecorder, QVideoFrameInput, QVideoFrame, QMediaFormat
except Exception as e:
    print('mp4: QtMultimedia not available:', e); sys.exit(2)
vin = QVideoFrameInput()
sess = QMediaCaptureSession(); sess.setVideoFrameInput(vin)
rec = QMediaRecorder(); sess.setRecorder(rec)
mf = QMediaFormat(QMediaFormat.FileFormat.MPEG4); mf.setVideoCodec(QMediaFormat.VideoCodec.H264)
rec.setMediaFormat(mf); rec.setQuality(QMediaRecorder.Quality.VeryHighQuality)
rec.setVideoResolution(QSize(W, H)); rec.setVideoFrameRate(1000.0 / 72.0)
rec.setOutputLocation(QUrl.fromLocalFile(os.path.abspath(outb + '.mp4')))
state = {'n': 0, 'err': None, 'done': False}
imgs = [frame_img(p, n % len(panels), len(panels)).convertToFormat(QImage.Format.Format_ARGB32) for n, p in enumerate(seq)]


def push():
    while state['n'] < len(imgs):
        f = QVideoFrame(imgs[state['n']])
        f.setStartTime(state['n'] * 72000); f.setEndTime((state['n'] + 1) * 72000)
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
