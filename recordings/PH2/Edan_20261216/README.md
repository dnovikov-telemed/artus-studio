# PH2 — Leeds Test Objects phantom (custom, made at Dmitry's request), Edan AX8, 16.12.2026

Copied by Claude from Dmitry's USB stick on 16.12.2026 ~19:08 (Vilnius); originals stay on the stick.

## Sources
- export\ = D:\Ultra_images\20261217010008\-20261217005224-\ (Edan export: Media\*.bmp 1200x900 + RawData\*.frm, exam.exm, export.log)
- store\  = D:\Ultra_Store\_20261215010650667\ (Edan store snapshots 00000001-00000004.bmp, 1200x900)
- Edan clock is about +6 h ahead of Vilnius (likely China time, UTC+8): Edan 00:52-00:54 on 17.12 = 18:52-18:54 on 16.12 in Vilnius.

## Edan settings (from the image overlay, same on all 3 export images)
- Probe L12-5HQ, preset TEST1 ALT B, B (Det)
- F 8-10, G 45, FR 105, DR 60, Zoom 1.0, D 4.0 cm; MI 0.9, TIS 1.9
- Focus: marker near the top of the scale (exact depth to be read from .frm/.exm)

## What is in the images (first look, Claude)
- 00000001.bmp (00:52:44): left part - single wires at ~12.5 / 25 / 37.5 mm and the 0.25 mm pitch groups (bright short dashes at ~12.5 and ~37.5 mm).
- 00000002.bmp (00:53:29): vertical wire column 3-43 mm (step 5 mm) with two grey-scale cylinders at ~23 mm: left darker (hypoechoic), right brighter (hyperechoic).
- 00000003.bmp (00:54:54): right part - crossed wire pairs at ~12.5 / 25 / 37.5 mm (seen as single dots in this plane), 0.5 mm pitch groups (dashes at ~12.5 and ~37.5 mm), edge of a bright cylinder at ~28 mm on the left.
- RawData has 00000002-00000004.frm (numbering differs from Media 1-3); mapping to be checked by time stamps.

## Open (Dmitry)
- Phantom model / Leeds drawing: attenuation (dB/cm/MHz), speed of sound, target contrasts (dB), crossed-wire geometry (separation at the faces, wire length).
- Same three views on ArtUs: 10 MHz, F18, P0, depth 40 mm, ArtUs Studio input + RF recording with header.json, ACI on (F2).

## First measurement (Claude, 16.12, corrected 19:40)
- Edan depth ruler: ticks every 2.5 mm, 48.0 px -> 19.2 px/mm, 0 mm at y = 120 (the first version used the "0" and "4" glyphs as ticks and gave 18.78 px/mm - wrong).
- Vertical wire column, view 00000002: Edan wires at 4.79 ... 39.22 mm, step 4.92 mm (label 5 mm, -1.6 %).
- ArtUs on the same view (ArtUs_20261216, file -2): 4.58 ... 39.12 mm, step 4.93 mm (-1.3 %).
- Both systems agree within 0.1-0.2 mm. The common -1.3...-1.6 % in the step would mean a phantom speed of sound of about 1560 m/s (both systems assume 1540) - to confirm with the Leeds data sheet.
- Both systems see the wires about 1.6-1.8 mm deeper than the label (3 mm -> ~4.6-4.8 mm): this is the phantom (window/membrane or label reference), not the Edan scale.
- Analysis and side-by-side images: C:\rx\recordings\PH2\analysis_20261216\.
