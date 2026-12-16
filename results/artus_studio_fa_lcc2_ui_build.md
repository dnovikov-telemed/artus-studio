# ArtUs Studio: frame averaging in the Edan chain, LCC knee "return_bright", Detail DR, Freeze recompute, dark interface, tint — build report, 15.12.2026

Task: C:\rx\TASK_artus_studio_fa_lcc2_ui.md.
- Program: C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe (build_edan.bat: msbuild=0, no warnings in the new code).
- Copies before editing: `<file>.bak_20261215b`, existing .bak files not overwritten:
  - sample\EdanChain.h/.cpp, FrameAvg.h/.cpp, ScDisplay.h/.cpp, ScEdanPage.h/.cpp, sampleDlg.h/.cpp, ScRecorder.h/.cpp, ScCompareWnd.cpp, sample.vcxproj(.filters);
  - tools\edantest\edantest.cpp, b.bat; tools\edanlive\edanlive.cpp, edanpage.cpp, b.bat, b_page.bat; tools\fa_offline\fa_offline.cpp, b.bat;
  - x64\Release\sc_interp.ini;
  - the old exe C:\rx\results\tools\fa_offline.exe.bak_20261215b.
- New files: sample\ScDarkUi.h/.cpp.
- Not touched: registry, TX, power, frequency, pulser, apodization.

## Keys
| key | action |
|---|---|
| **Shift+F12** (new) | Frame averaging of the Edan chain: Off → Traditional 1 → 2 → 3 → Adaptive → Off. On each press: large "FA: <mode>" in the image for 1 s, message in the title and on the Edan tab, beep |
| F12 | LCC on/off (as before) |
| Shift+F2 | FA of the native path (unchanged) |
| F9 | also reloads [lcc] (Detail DR, knee_mode), [edan_fa], [display] (dark_ui, tint); changes shown in the title |

## 1. Frame averaging in the Edan chain
- **Where:**
  - EdanChain::Render (sample\EdanChain.cpp), after LCC and the gray conversion, on float gray before rounding to 8 bits.
  - Grid: the output raster (Edan raster 623×254, or the full grid when "Edan raster" is off).
  - Class EdanFa; the state lives in the output thread.
- **Modes** (ini [edan_fa] mode=off|trad1|trad2|trad3|adaptive, default off):
  - trad1/2/3: y ← y + a·(x − y), a = 1 − exp(−Δt/τ). Δt = actual interval between I+Q frames (arrival time in OnIqFrame). τ = 16 / 27 / 50 ms (tau_trad1_ms … tau_trad3_ms).
  - adaptive: the same FrameAverager (FrameAvg.cpp) with the parameters of ini [fa] (no duplicates).
    - New entry FrameAverager::ProcessF: float gray → 8.8 input (x256 = round(g·256)). The rest of the algorithm is unchanged (templated over the input type).
- **Averaging starts anew** after:
  - a change of I+Q geometry (depth, line density) — at once, in the output thread;
  - a change of frequency / probe / focus / power / depth / density — checked once per second;
  - Edan chain on/off;
  - Freeze → Run.
- **Freeze / Cine:** one frame without averaging (see section 4).
- **Interface:**
  - list "Frame averaging (Shift+F12)" on the Edan tab;
  - status line: mode, τ, actual Δt, weight of the new frame, frames since reset;
  - title: "| FA <mode>".
- **header.json:** block `edan_fa` {mode, tau_ms | parameters of adaptive, view{tint_enabled, tint_rgb, dark_ui}}.
  - Written to the RF <name>.header.json and to the input-recording header.json.

### Checks without the device
**Step response trad1–3** (edantest, results\fa_lcc2_vectors.txt): step 50 → 250 levels, frame intervals with ±10 % spread, 8-bit output, τ = −t / ln(1 − r).
| mode | τ set, ms | frames/s | τ measured, ms | deviation, % |
|---|---|---|---|---|
| trad1 | 16 | 33 | 15.90 | −0.60 |
| trad2 | 27 | 33 | 27.11 | +0.40 |
| trad3 | 50 | 33 | 49.96 | −0.08 |
| trad1 | 16 | 60 | 16.02 | +0.11 |
| trad2 | 27 | 60 | 26.92 | −0.31 |
| trad3 | 50 | 60 | 50.04 | +0.07 |
All within 5 %.

**Adaptive, bitwise checks:**
- 60 frames of the 10.12 recording through the chain with adaptive, dumped to results\fa_lcc2\edan_fa_adaptive.efa/.efo.
- `fa_offline.exe --float` (new mode, the same FrameAvg.cpp) on that dump: **60 frames, 0 different pixels → BITWISE EQUAL** (results\fa_lcc2\fa_offline_float.txt).
- Gray with integer values: ProcessF(float) = Process(uint8) → 0 different pixels.
- The native FA path is unchanged: the new fa_offline on REC-20261126-130101 gives fa_out.bin (303 MB) **byte for byte equal** to the old exe; metrics.json is the same.

**Frame time per mode** (edantest, 200 frames, 4 threads, 33 frames/s time stamps; this laptop gives ±20 % between runs):
| frame averaging | LCC | frame avg / max, ms | averaging part avg / max, ms |
|---|---|---|---|
| off | off | 3.37 / 3.88 | — |
| trad1 | off | 3.54 / 4.02 | 0.33 / 0.47 |
| trad2 | off | 3.62 / 4.21 | 0.34 / 0.55 |
| trad3 | off | 3.71 / 5.12 | 0.35 / 0.67 |
| adaptive | off | 5.30 / 6.55 | 1.86 / 2.65 |
| off | on (return_bright) | 6.57 / 8.40 | — |
| trad1 | on | 6.89 / 8.05 | 0.35 / 0.51 |
| trad2 | on | 6.69 / 8.06 | 0.35 / 0.46 |
| trad3 | on | 6.61 / 7.46 | 0.34 / 0.45 |
| adaptive | on | 8.12 / 9.44 | 1.85 / 2.82 |

**Live path with the output thread** (edanlive, 200 frames at 33 frames/s, results\fa_lcc2\edanlive_modes.txt):
- every mode, with and without LCC: 200 of 200 frames computed and shown, 0 skipped;
- averaging part: trad 0.21–0.22 ms, adaptive 0.87–0.90 ms;
- the whole frame with LCC + adaptive: 6.27 ms on average, max 8.89 ms (the interval between frames is 30 ms).

## 2. LCC knee "return_bright"
- Knee modes:
  - flat: as before;
  - return: knee < |d| ≤ 2·knee → y = m + sign(d)·(k·knee + (2 − k)·(|d| − knee)); |d| > 2·knee → y = m + d;
  - return_bright (default): return for d > 0, flat for d ≤ 0.
- Code: EdanChain.cpp, LccCompressRow (SSE2, same formulas as lcc.py).
- ini [lcc] knee_mode; on the tab, list "knee mode".

**Vectors** (edantest; the test reads knee_mode from json; vectors without it = flat). All OK: ≤ 1 level, ≥ 99 % exact, device buffer layout bitwise the same.
| set | knee mode | box | exact | |diff| = 1 | max |
|---|---|---|---|---|---|
| G46 DR60 (Edan) | — | — | 158242 / 158242 (100.000 %) | 0 | 0 |
| G46 DR96 | — | — | 100.000 % | 0 | 0 |
| G50 DR66 | — | — | 158241 (99.999 %) | 1 | 1 |
| G60 DR66 TGC4 +27.5 | — | — | 100.000 % | 0 | 0 |
| LCC k0.68 knee12 w1.5 bias0 | flat | 67×13 | 99.999 % | 1 | 1 |
| LCC k0.50 knee off w1.0 | flat | 45×9 | 99.999 % | 1 | 1 |
| LCC k0.80 knee6 w2.5 | flat | 111×21 | 99.999 % | 2 | 1 |
| LCC k0.68 knee12 w1.5 bias1 | flat | 67×13 | 100.000 % | 0 | 0 |
| lccrb k0.68 knee12 w1.5 | return_bright | 67×13 | 158241 (99.999 %) | 1 | 1 |
| lccrb k0.62 knee10 w1.6 | return_bright | 71×15 | 158241 (99.999 %) | 1 | 1 |
| lccrb k0.50 knee6 w1.0 | return_bright | 45×9 | 158242 (100.000 %) | 0 | 0 |

The old 4 Edan and 4 LCC flat vectors give the same numbers as on 14.12. Calibration test: 0.000 dB.

## 3. Detail DR instead of the k slider
- ini [lcc] detail_dr (range 36–150, step 2; detail_min/max/step/default). k = DR / Detail DR, limited to k_min…k_max (0.40…1.00).
- Recomputed on every DR change (ScEdanApply). In ini, `k` is written only as a derived value and is not read.
- **Migration:** Dmitry's ini had k=0.66 at DR 62. It became detail_dr=94, so k = 62/94 = 0.66: the picture is the same.
- **Tab:** slider "Detail DR, dB" with a large value; under the name, small "k = DR / Detail DR = 0.77". When Detail DR ≤ DR: "k = 1.00: LCC has no effect". The k slider is removed.
- **header.json** `lcc`: detail_dr, k (derived, with DR), knee_mode, plus the rest as before.

## 4. Freeze: recompute the frame
- **Output thread** (ScDisplay.cpp) keeps the last I+Q frame. It recomputes the frame on any change of Edan parameters (Gain/DR/TGC/LCC/F12/Detail DR/knee) and of the tint when:
  - the program is frozen (SetFrozen from FreezeRun, plus a check of the scan state every 0.5 s), or
  - no I+Q frame came for 0.3 s.
- No averaging in this state. Status line: "FROZEN: one frame recomputed from its I+Q, no frame averaging (<mode> after Run); recomputed N".
- **Check** (edanlive, every mode): Freeze → Gain +6 → LCC switch gives 3 recomputed and drawn frames, "single frame" = yes → OK.
- **Cine:** if the SDK delivers I+Q frames during Cine, each one is shown without averaging. If it does not, the last frame is recomputed. **Check on the device** which of the two happens.

## 5. Dark interface (ini [display] dark_ui=1, default 1)
- **Done in full; work was small** — one module ScDarkUi.cpp of about 90 lines (window subclass of every window that has child windows).
  - Dark background (RGB 45,45,48): main window, all tab pages, status lines, area around the image.
  - Light text (225,225,225) on all labels, check boxes, radio buttons, group boxes, edit fields.
  - The program's own colours stay, lightened (the red/green "Postprocessing" line).
  - Applied once, 1 s after start, when all windows exist.
  - Snapshots:
    - Edan tab: results\fa_lcc2\edan_tab_dark.png (light for comparison: edan_tab_light.png);
    - main window: results\fa_lcc2\artus_studio_dark.png.
- **Kept the system look:** push buttons (white), drop-down lists, tab headers, title bar, slider thumbs. Making them dark needs owner-draw of each control (more than 0.5 day); not done.
- The image is not touched.

## 6. Tint
- ini [display] tint_enabled=0, tint_rgb=0.87,0.91,1.00. Checkbox "Edan tint" on the Edan tab: message + beep, saved in ini.
- Done in the output palette (ScOwnDisplay::SetTint, R/G/B of every gray level × coefficients). Works for every ScInterp output.
- RF data and recordings are not changed. header.json `edan_fa.view.tint_enabled` / `tint_rgb`.

## Check on the device: done by accident
- At about 16:30 on 15.12 I started ArtUsStudio.exe to take a picture of the dark window. The device turned out to be connected, and the program started scanning in its usual way (settings from ini, TX not changed).
- It ran from 16:30:57 to 16:32:27. Then I closed it with the window close command.
- From sc_interp.log:
  - Edan chain ON, LCC ON (Detail DR 94, k 0.66, knee 13 dB return_bright, window 2.5 mm, box 111×21);
  - frame 6.0 ms on average (max 7.9), LCC 2.6 ms;
  - [PERF]: acquisition 33.0–33.5 frames/s, ScInterp output 33.0–33.5 frames/s.
  - Frame rate does not drop.

## Other
- **Adaptive takes τ from [fa]:** now tau=0.30 s. The task names 0.2 s. I did not change [fa], because it also drives the native FA (Shift+F2). For 0.2 s, set `[fa] tau=0.20` and press F9.
- **The word «наш»:**
  - not in any new code, ini or comments;
  - two old ini comments with "our" ([display]) rewritten;
  - old comments of 25.11 in sampleDlg.cpp still contain «наш» — not touched.
- **Line endings:** `sed -i` in Git Bash turned sampleDlg.cpp, fa_offline.cpp and edantest.cpp to LF. Converted back to CRLF.
- **Edan tab layout:** to fit the new rows (467×704 px):
  - the header is one line;
  - TGC = 0, Calibration and TGC mode are in one row;
  - TGC sliders are 84 px.
  - All status lines are visible (edan_tab_light.png).

## Steps for Dmitry (device, CIRS 040GSE, then neck)
1. Start C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe. Within 1 s the window turns dark grey.
2. RF source Hilbert I+Q (as before). Press F4 (ScInterp output), then F2 (Edan chain on).
3. Open the "Edan" tab (main tabs at the top right).
4. Press Shift+F12 several times. Each press shows large "FA: Traditional 1 / 2 / 3 / Adaptive / Off" in the image for 1 s, a beep, and the mode in the "Frame averaging" list. Compare each mode with the probe still and in slow motion.
5. LCC: F12 on. The "knee mode" list shows return_bright. Look at the threads (9 / 19 / 29 mm): they should not get dimmer than with LCC off (F12 again).
6. Move "Detail DR, dB". The small text under it shows k. When Detail DR ≤ DR, the text reads "k = 1.00: LCC has no effect".
7. Press Freeze. Change Gain / DR / F12 / Detail DR: the image must change at once. The tab status reads "FROZEN: one frame recomputed …". Press Run.
8. Optional: "Edan tint" checkbox: a bluish tint plus a message.
9. Make a short input and RF recording and send me header.json. It should contain the blocks lcc (detail_dr, k, knee_mode), edan_fa and device.
