# Video "0 deg / compound without gate / compound with gate" from the arrays of compound_motion_check.py (frames_<rec>\NN.npy:
# [L of the newest 0 deg subframe, L compound, L compound + gate, m]). Half speed: one output per 72 ms (subframes 36 ms apart).
# mp4 (H.264) through PySide6 QtMultimedia (QVideoFrameInput -> QMediaRecorder, FFmpeg backend of Qt); also a GIF (Pillow) and a PNG strip.
# py compound_motion_video.py <frames dir> <out base path without extension> [repeats]
import sys, os, glob
import numpy as np

src, outb = sys.argv[1], sys.argv[2]
rep = int(sys.argv[3]) if len(sys.argv) > 3 else 3
files = sorted(glob.glob(os.path.join(src, '*.npy')))
arrs = [np.load(f) for f in files]
idx = [int(os.path.basename(f)[:2]) for f in files]
DZ, DEC = 0.01925, 5                      # 5 samples -> 0.096 mm per row (beams 0.1003 mm)
top = float(np.percentile(np.stack([a[1] for a in arrs]), 99.7)); DR = 60.0


def gray(L):
    S = L.shape[0] // DEC * DEC
    Ld = L[:S].reshape(-1, DEC, L.shape[1]).mean(axis=1)
    return (np.clip((Ld - (top - DR)) / DR, 0, 1) * 255).astype(np.uint8)


def tint(g, m):
    S = m.shape[0] // DEC * DEC
    md = m[:S].reshape(-1, DEC, m.shape[1]).mean(axis=1)
    rgb = np.stack([g, g, g], -1).astype(np.float32)
    on = md > 0.5
    rgb[on] = rgb[on] * 0.8 + np.array([255, 190, 0], np.float32) * 0.2
    return rgb.astype(np.uint8)


panels = []
for a, k in zip(arrs, idx):
    g0, gc, gg = gray(a[0]), gray(a[1]), gray(a[2])
    panels.append((np.stack([g0] * 3, -1), np.stack([gc] * 3, -1), np.stack([gg] * 3, -1), tint(gg, a[3]), float(a[3].mean()), k))
h, w = panels[0][0].shape[:2]
GAP, HEAD = 8, 44
W = 4 * w + 3 * GAP; W = (W + 15) // 16 * 16     # H.264 (Media Foundation) wants multiples of 16
H = h + HEAD; H = (H + 15) // 16 * 16
titles = ['0 deg (newest)', 'compound, no gate', 'compound + motion gate', 'gate: m > 0.5 tinted']

from PySide6.QtGui import QImage, QPainter, QColor, QFont, QGuiApplication
from PySide6.QtCore import Qt, QUrl, QTimer, QSize
app = QGuiApplication.instance() or QGuiApplication(sys.argv)     # fonts for QPainter need the application object


def frame_img(p, n, nall):
    img = QImage(W, H, QImage.Format.Format_RGB888); img.fill(QColor(0, 0, 0))
    qp = QPainter(img)
    for c in range(4):
        arr = np.ascontiguousarray(p[c])
        qi = QImage(arr.data, w, h, 3 * w, QImage.Format.Format_RGB888)
        qp.drawImage(c * (w + GAP), HEAD, qi)
        qp.setPen(QColor(255, 255, 255)); qp.setFont(QFont('Arial', 11))
        qp.drawText(c * (w + GAP) + 4, 18, titles[c])
    qp.setFont(QFont('Arial', 9)); qp.setPen(QColor(200, 200, 200))
    qp.drawText(4, 38, 'subframe %d (%d/%d), mean m %.2f, half speed (72 ms per output), DR %.0f dB, %.0f x %.1f mm' % (p[5], n + 1, nall, p[4], DR, h * DEC * DZ, w * 0.1003))
    qp.end()
    return img


seq = [p for _ in range(rep) for p in panels]
# PNG strip + GIF (always)
from PIL import Image
pil = []
for n, p in enumerate(panels):
    im = frame_img(p, n, len(panels)).convertToFormat(QImage.Format.Format_RGB888)
    b = np.frombuffer(im.constBits(), np.uint8, count=im.sizeInBytes()).reshape(H, im.bytesPerLine())[:, :3 * W].reshape(H, W, 3).copy()
    pil.append(Image.fromarray(b))
pil[0].save(outb + '.gif', save_all=True, append_images=pil[1:], duration=72, loop=0)
pil[len(pil) // 2].save(outb + '_mid.png')
print('gif:', outb + '.gif', len(pil), 'frames', W, 'x', H)

# mp4 through QtMultimedia
try:
    from PySide6.QtMultimedia import QMediaCaptureSession, QMediaRecorder, QVideoFrameInput, QVideoFrame, QVideoFrameFormat, QMediaFormat
except Exception as e:
    print('mp4: QtMultimedia not available:', e); sys.exit(2)
vin = QVideoFrameInput()      # format from the first frame
sess = QMediaCaptureSession(); sess.setVideoFrameInput(vin)
rec = QMediaRecorder(); sess.setRecorder(rec)
mf = QMediaFormat(QMediaFormat.FileFormat.MPEG4); mf.setVideoCodec(QMediaFormat.VideoCodec.H264)
rec.setMediaFormat(mf); rec.setQuality(QMediaRecorder.Quality.VeryHighQuality)
rec.setVideoResolution(QSize(W, H)); rec.setVideoFrameRate(1000.0 / 72.0)
rec.setOutputLocation(QUrl.fromLocalFile(os.path.abspath(outb + '.mp4')))
state = {'n': 0, 'err': None, 'done': False}
imgs = [frame_img(p, n % len(panels), len(panels)).convertToFormat(QImage.Format.Format_ARGB32) for n, p in enumerate(seq)]


state['tries'] = 0
def push():
    while state['n'] < len(imgs):
        f = QVideoFrame(imgs[state['n']])
        f.setStartTime(state['n'] * 72000); f.setEndTime((state['n'] + 1) * 72000)
        r = vin.sendVideoFrame(f)
        state['tries'] += 1
        if state['tries'] <= 3: print('send frame %d: valid %s, format %s, size %s -> %s' % (state['n'], f.isValid(), f.pixelFormat(), f.size(), r), flush=True)
        if not r: return          # wait for readyToSendVideoFrame
        state['n'] += 1
    rec.stop()


def on_err(e, s):
    state['err'] = '%s %s' % (e, s); print('recorder error:', e, s); app.quit()


def on_state(s):
    print('recorder state:', s, flush=True)
    if s == QMediaRecorder.RecorderState.RecordingState: QTimer.singleShot(0, push)
    if s == QMediaRecorder.RecorderState.StoppedState and state['n'] >= len(imgs): state['done'] = True; app.quit()


vin.readyToSendVideoFrame.connect(push)
rec.errorOccurred.connect(on_err)
rec.recorderStateChanged.connect(on_state)
rec.record()
retry = QTimer(); retry.timeout.connect(lambda: push() if state['n'] < len(imgs) and rec.recorderState() == QMediaRecorder.RecorderState.RecordingState else None); retry.start(50)
QTimer.singleShot(60000, app.quit)
app.exec()
ok = state['done'] and os.path.exists(outb + '.mp4') and os.path.getsize(outb + '.mp4') > 0
print('mp4:', outb + '.mp4', 'frames sent', state['n'], 'of', len(imgs), 'size', os.path.getsize(outb + '.mp4') if os.path.exists(outb + '.mp4') else 0, 'OK' if ok else 'FAILED', state['err'] or '')
sys.exit(0 if ok else 1)
