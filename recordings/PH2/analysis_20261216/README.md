# PH2 analysis 16.12.2026 (Claude) - Edan AX8 L12-5HQ vs ArtUs L15-7H40-A5 on the Leeds phantom

cmp1..3.png: left Edan export (00000001..3.bmp, G45 DR60, 19.2 px/mm), right ArtUs I+Q (files -1..-3) rendered with the ACI reference (edan_chain.py + lcc.py): G45, DR60, LCC return_bright, Detail DR 86, knee 14, window 2.5 mm, P_cal F18 U_F1p2, single frame (no FA). Same mm scale.

Results (scripts prep.py, meas*.py; Edan gray -> dB as gray*60/256 by the GDR-1 model):
- Wire depths agree within 0.1-0.2 mm; step 4.92 (Edan) / 4.93 (ArtUs) mm vs 5 mm label.
- Brightness vs depth (lateral median, view 1): equal to 0.2-0.7 dB at 2-12 mm; ArtUs 4-6 dB darker from 14 mm to 40 mm.
- Lateral -6 dB wire width (vertical column): Edan ~0.36-0.47 mm at all depths; ArtUs 0.4-0.5 mm to 19 mm, 0.6 at 24, 0.8 at 29-34, 0.9 at 39 mm. Axial: Edan 0.26-0.36, ArtUs 0.19-0.35 mm. Edan widths are from the 8-bit display image (its own processing included).
- Dark cylinder: -3.0 dB (Edan) / -3.1 dB (ArtUs). Bright cylinder: +3.7 / +6.3 dB - ROI placement not yet reliable, to redo.

## Apodization check and calibration transfer (Claude, 16.12 ~19:35)
Lateral median of L = 20lg(|I+jQ|+0.5), 1 mm smoothing, 3 ArtUs frames, vs calib profiles on CIRS 040GSE (F18, P0, 10 MHz):
- 0.25-1 mm: today 3.6-6.5 dB below U_F1p2 and 7-10 dB below standard apod -> phantom surface/window differs from CIRS, the "-3.2 dB at 0.5 mm" signature cannot be used here.
- 2-10 mm: today - U_F1p2 = -0.5 ... +0.2 dB; today - standard = -1.4 ... -0.2 dB (standard is 0.4-0.9 dB above U_F1p2 there). Leans to U_F1p2 being active, not conclusive.
- 13-20 mm: +0.4 ... +1.2 dB vs U_F1p2; 25-39 mm: +2 ... +3 dB (Leeds phantom attenuates somewhat less than CIRS 040GSE, or scatters more).
- So the ACI calibration transfers to the Leeds phantom within about +-1 dB down to 20 mm. The 4-6 dB difference to Edan at 14-40 mm comes mostly from the Edan side (its image on Leeds is 5-8 dB brighter at depth than its CIRS profile T(z); preset TEST1 ALT B / F 8-10 instead of F 8-11, Edan TGC not recorded).
- Decisive apodization test: one ArtUs frame in air (10 MHz, F18, P0) vs C:\rx\recordings\APOD3\14.34.10_14-12-2026_L15-7H40-A5-air_UF12_10.bin (U_F1p2).

## View 3 details (Claude, 16.12 ~20:20)
- 0.5 mm pitch row at 12 mm: second echo 1.0 mm below on both systems. ArtUs: main +35.7 dB, second +16.3 dB above background (19 dB below main). Edan (display, DR60): main +21.3, second +8.3 dB above background (13 dB below main). Same distance on both -> property of the phantom/row, not ArtUs pulse ringing; more visible on ArtUs because its wires stand ~15 dB higher above the speckle.
- Single wires (view 2): both systems show a weak tail ~0.5-0.6 mm below the wire (pulse tail).
- Crossed pair: ArtUs sees two wires 0.7 mm apart laterally with 0.10 mm depth difference at both 12 and 25 mm (merged at 37 mm, lateral resolution 0.9 mm). Equal separation at two depths -> no elevation tilt; 0.1 mm depth step ~ one wire passing over the other. Edan shows them merged -> its plane was closer to the crossing.
