# mask_png.py - picture of the cells excluded by ScCal::Level on frame 1 of the ELEV1 recording (calib_test 1b): B-mode (DR 60) + red mask
# py mask_png.py <recording.bin> <mask.bin> <out.png>
import sys, numpy as np
from PIL import Image
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
h, I, Q = next(iter(read_rf5(sys.argv[1])))
L = 20 * np.log10(np.hypot(I.astype(float), Q.astype(float)) + 0.5)     # [samples, beams]
m = np.fromfile(sys.argv[2], np.uint8).reshape(L.shape)
g = np.clip((L - (np.median(L) - 25)) / 60 * 255, 0, 255)
rgb = np.stack([g, g, g], -1)
rgb[m == 1] = rgb[m == 1] * 0.4 + np.array([255, 0, 0]) * 0.6
im = Image.fromarray(rgb.astype(np.uint8)).resize((L.shape[1] * 2, L.shape[0] // 2), Image.BILINEAR)   # 0.2 mm per px laterally, 0.0385 mm axially
im.save(sys.argv[3]); print('saved', sys.argv[3], im.size, 'excluded %.1f %%' % (100 * m.mean()))
