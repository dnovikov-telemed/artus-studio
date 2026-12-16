# ArtUs Studio: frame averaging before LCC (dB, native I+Q grid), Freeze keeps the averaging, own Adaptive parameters - build report, 15.12.2026 (evening)

Task: C:\rx\TASK_artus_studio_fa_order.md. All check tables: **C:\rx\results\fa_order_vectors.txt**; raw outputs in C:\rx\results\fa_order\.

- **Program:** C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe (build_edan.bat: msbuild=0; no warnings in the changed files). The build of 15.12b was saved first as **ArtUsStudio.exe.bak_20261215c**.
- **Not run:** ArtUsStudio.exe and no other program that works with the device. The device was not used; everything below is offline (recording of 10.12) or in test programs without the device.
- **Copies `.bak_20261215c` made before editing** (no existing .bak overwritten):
  - sample\EdanChain.h/.cpp, FrameAvg.h/.cpp, ScDisplay.h/.cpp, ScEdanPage.h/.cpp, sampleDlg.h/.cpp;
  - tools\edantest\edantest.cpp, b.bat; tools\edanlive\edanlive.cpp, edanpage.cpp, b.bat; tools\fa_offline\fa_offline.cpp;
  - x64\Release\sc_interp.ini; C:\rx\results\tools\fa_offline.exe; C:\rx\CLAUDE.md.
- **New files:**
  - tools\fa_order\: fa_order.cpp, faref.cpp, recio.h, b.bat, b_ref.bat;
  - ref\ (copy of the 15.12b chain sources, for check 2).
- **Not touched:** registry, TX, power, frequency, pulser, apodization.

## 1. Order of the chain
| order (ini [edan_fa] order) | chain | frame averaging works on |
|---|---|---|
| **before_lcc** (default) | L → **FA** → LCC → x → gray | level L = 20·lg(\|I+jQ\| + 0.5), dB, float, native I+Q grid (2075 × 384) |
| after_gray (for A/B) | L → LCC → x → gray → **FA** | float gray of the output raster (623 × 254), as on 15.12b, bitwise unchanged (check 2) |

Code: EdanChain.cpp. EdanFa::ProcessL is the new before_lcc path; EdanChain::Render calls it after phase 1 (L) and before LCC.
- If LCC is off, −P_cal + T is added after FA, row by row.
- LCC, x and gray are unchanged; their input is the averaged L.

**Traditional 1/2/3:** y ← y + a·(L − y), a = 1 − exp(−Δt/τ). Δt is the actual interval between I+Q frames; τ comes from tau_trad1..3_ms.

**Adaptive:** the same FrameAverager (FrameAvg.cpp, mode simple). The algorithm is unchanged.

### Representation of L for Adaptive (task 2.1)
The algorithm works in 8.8 fixed point: input x256 = 0…65280 (0…255 "levels" × 256); the state S is uint16.
- **Range of L:** with int16 I, Q, L lies in −6.02 dB (\|I+jQ\| = 0) … +93.32 dB (\|I+jQ\| = √2·32768). That is 99.3 dB.
- **Choice:** u = (L + 6.25) · 2.56 levels, so x256 = round((L + 6.25) · 655.36). Code: FaDbToX256 / FaX256ToDb in FrameAvg.h.
  - The whole possible range maps to u = 0.59 … 254.90 levels: no clipping, no overflow (limit 255).
  - The 10.12 data reach −6.02 … 74.07 dB → u = 0.59 … 205.63 (results\fa_order\level_range.txt).
  - 1 level = 1/2.56 = **0.390625 dB**. Quantisation of the averaged L: 1/655.36 = 0.0015 dB.
- **Threshold:** thr_levels = thr_adaptive_db · 2.56. For 2.34 dB that is 5.9904 levels.
  - The threshold is the same in dB for every DR (check 6).
  - after_gray keeps its threshold in gray levels: thr_adaptive_db · 256 / DR. At DR 60, 2.34 dB = 9.98 levels, as before.
- **Window:** win_adaptive_mm is converted to steps of the I+Q grid: 1.00 mm → 52 samples (dz 0.01925 mm) × 10 beams (dx 0.100 mm).
  - FrameAverager takes rows = depth samples. Its box window and the update are integer and separable, so the result is the same as with rows = beams.
  - fa_offline reproduces it bitwise (checks 4, 5).
- **Averaged L** = FaX256ToDb(S): the state itself, not the 8-bit output of the algorithm.
- **Added for statistics only:** FrameAverager computes the mean, min and max weight k of each frame (FaStats kMean, kLo, kHi). The state update is unchanged. The native FA (Shift+F2) output is byte for byte the same (see "Native FA").

### Reset of the averaging
As before: I+Q geometry (at once), and frequency / probe / focus / power / depth / line density (polled every 1 s). Also Edan chain on/off and Freeze → Run.
**New:** a change of order also resets it.

## 2. Own parameters of Adaptive (ini [edan_fa])
```
mode=off
order=before_lcc          ; before_lcc | after_gray
tau_adaptive_s=0.2        ; 0.05..1.5
thr_adaptive_db=2.34      ; 0.5..15
win_adaptive_mm=1         ; 0.5..3
tau_trad1_ms=16 / tau_trad2_ms=27 / tau_trad3_ms=50
```
- A value out of range gives "ERROR in ini [edan_fa]: …" in the title and on the tab; the default is used.
- **[fa] is no longer read by the Edan chain.** ScFaApply no longer passes m_fa to it. [fa] itself and the native FA (Shift+F2) are not changed.
- **Status line on the Edan tab**, for example:
  `Frame averaging: Adaptive, Before LCC (tau 0.20 s, threshold 2.34 dB, window 1.00 mm); dt 30.2 ms, weight 0.142 (min 0.141, max 1.00); frames 120`
  It shows mode, order, τ, threshold in dB, actual Δt, weight of the new frame (Adaptive: mean over the frame, plus min / max) and frames since the reset.

## 3. Freeze keeps the averaging (before_lcc)
- **Live frames:** the output thread (ScDisplay.cpp) runs the averaging. The averaged L (float, native grid) stays in EdanFa together with its geometry. Mode, order and reset are applied to live frames only.
- **In Freeze:**
  - Any change of Gain / DR / TGC / Detail DR / knee / LCC (F12) / tint recomputes the frame from the **stored averaged L**. Nothing is averaged anew.
  - Status: `FROZEN: averaged frame (<mode>, N frames) recomputed; recomputed M`.
  - The first recompute right after Freeze is bitwise the last live frame (check 7).
- **Change of FA mode or order in Freeze** (Shift+F12, either list, F9):
  - the image does not change;
  - title and tab show `<source>: FA change applies after Run - Frame averaging: …`, with a beep;
  - the new mode or order starts with the first frame after Run, from a reset.
- **after_gray or FA off:** as before, one frame recomputed from its I+Q without averaging.
- **Cine:** an I+Q frame that arrives more than 200 ms after Freeze counts as Cine. It is shown alone, without averaging: `FROZEN / Cine: I+Q frames shown one by one, no frame averaging (N)`.
  - After such frames, a change recomputes the last I+Q frame alone: the stored averaged L belongs to the moment of Freeze.
  - Frames within 200 ms after Freeze still count as live (a frame in flight).
  - **Whether the SDK sends I+Q frames during Cine must be checked on the device** (step 6 below).

## 4. header.json, block edan_fa
Examples (written to the RF header and to the input-recording header, as before):
- before_lcc, Adaptive:
  `{"mode": "adaptive", "order": "before_lcc", "grid": "native", "tau_adaptive_s": 0.2, "thr_adaptive_db": 2.34, "win_adaptive_mm": 1, "fa_mode": "simple", "thr_levels": 5.9904, "input": "x256 = round((L + 6.25) * 655.36), 1 level = 0.390625 dB", "rule": "...", "view": {...}}`
- Traditional: `{"mode": "trad2", "order": ..., "grid": ..., "tau_ms": 27, ...}`
- Off: `{"mode": "off", "order": ..., "grid": ...}`
- after_gray Adaptive also carries "dr" and its thr_levels. The block is refreshed on every change of DR.
- `view` (tint, dark_ui) is as before.

## 5. Interface
| key / control | action |
|---|---|
| Shift+F12 | FA mode Off → Traditional 1 → 2 → 3 → Adaptive. Live: large "FA: <mode>" in the image for 1 s + message + beep. Frozen: "FA change applies after Run" + beep, image unchanged |
| Edan tab, row "FA (Shift+F12), position:" | left list = mode, right list = **Before LCC / After gray** (new). Change: message in title and tab + beep |
| F9 | also reads order, tau_adaptive_s, thr_adaptive_db, win_adaptive_mm; changes shown in the title |
| F12, Shift+F2 | as before |

- **Tab layout:** both FA lists share one row; TGC sliders 84 → 72 px. All status lines fit in the 467 × 704 tab.
- **Snapshots:** results\fa_order\edan_tab_light.png and edan_tab_dark.png.

## 6. C:\rx\CLAUDE.md
Added one line to "## Правила" (copy CLAUDE.md.bak_20261215c): "Не запускать ArtUsStudio.exe и другие программы, работающие с прибором, …". Nothing else changed.

## 7. Checks without the device (tables: fa_order_vectors.txt)
Recording: 10.12 Hilbert I+Q has **20 frames** (2075 × 384). Longer runs cycle them. "Still scene" = these 20 frames on the still phantom.

| # | check | result |
|---|---|---|
| 1 | FA off: 11 vectors (4 Edan, 4 LCC flat, 3 LCC return_bright) + 9 extra; calibration | **same numbers as fa_lcc2_vectors.txt**: ≤ 1 level, 99.999–100 % exact, device layout bitwise; calibration 0.000 dB |
| 2 | order = after_gray = build of 15.12b | every mode × LCC off/on × DR 60/90 × 40 frames: 253 187 200 bytes, **cmp: bitwise same** |
| 3 | Traditional before_lcc, step L 40 → 60 dB, ±10 % intervals, 33 and 60 frames/s | τ 16.00 / 27.00 / 50.00 ms, deviation 0.00 % (limit 5 %): the float output follows the formula exactly |
| 4 | Adaptive, still scene, 60 frames → fa_offline --float (new format EFA2) | **BITWISE EQUAL**, 60 frames × 796 800 samples (float). Motion 0.53 %, mean weight 0.141 |
| 5 | Adaptive with motion, 100 frames → fa_offline --float | **BITWISE EQUAL**, 100 frames; per-frame statistics also the same |
| 6 | the same 100 frames at DR 60 and DR 90 | averaged L bitwise the same in **100 of 100** frames |
| 7 | Freeze in the live output thread, every FA mode, both orders, LCC off / 1.5 / 2.5 mm (20 runs) | every recomputed frame = offline render with the new values, **bitwise, 100 of 100**. before_lcc: from the stored averaged L, which stays unchanged; the first recompute = last live frame. σ before / after Gain +6 differs by ≤ 0.002 dB (limit 0.1) |
| 8 | before_lcc vs after_gray | table below |
| 9 | frame time | tables below; **0 skipped frames in every edanlive run** |

**Check 5 — Adaptive before_lcc with motion.**
- Synthetic motion: frames of 10.12 shifted, edges repeated. Shifts per frame: across 1 line = 0.1 mm (3.3 mm/s at 33 frames/s); across 3 lines = 0.3 mm (10 mm/s); depth 5 samples = 0.096 mm.
- DR 60, LCC return_bright. Per segment (20 frames; frame 1 is taken as is and left out):

| segment | motion, % of samples (mean / max) | mean weight k | k min | k max | kmin at rest |
|---|---|---|---|---|---|
| rest | 0.71 / 2.38 | 0.1415 | 0.1406 | 1.0000 | 0.1406 |
| across 1 line/frame | 88.89 / 94.15 | 0.4441 | 0.1406 | 1.0000 | 0.1406 |
| across 3 lines/frame | 87.86 / 94.83 | 0.7482 | 0.1406 | 1.0000 | 0.1406 |
| depth 5 samples/frame | 97.00 / 99.45 | 0.7910 | 0.1406 | 1.0000 | 0.1406 |
| rest again | 1.11 / 3.19 | 0.1425 | 0.1406 | 1.0000 | 0.1406 |

- At rest k = 0.141: the time constant is 1/0.141 ≈ 7 frames (τ 0.2 s at 30.2 ms between frames), and the noise-equivalent number of averaged frames is (2 − k)/k ≈ 13.
- With a 2.34 dB threshold, 0.1 mm/frame across already marks 89 % of samples as "motion". Even so the mean weight is 0.44, so part of the averaging stays.

**Check 7 — how σ was measured.** σ is measured in dB on the gray of the zone 30–38 mm: gray minus local mean (2 × 2 mm).
- The first version counted each frame on its own unclipped samples. It failed even with FA off: 0.13–0.50 dB, because Gain +6 moves samples into and out of 0 / 255.
- The final version counts both frames on the same samples, unclipped in both (93.5–98.9 % of the zone). Then:
  - FA off: 0.000–0.001 dB;
  - before_lcc: ≤ 0.002 dB;
  - after_gray (one frame instead of the averaged one): 0.015–0.063 dB.
- On this still phantom the spatial speckle dominates the zone, so σ hardly shows the gain in noise. The 11–13 dB jump the task describes concerns the noise in deep, signal-poor areas; this recording does not show it.
- What check 7 does prove: before_lcc recompute = the averaged frame, bitwise. after_gray recompute = one frame, which differs from the live image.

**Check 8 — before_lcc vs after_gray** (for discussion, no thresholds).
- Settings: Adaptive, LCC return_bright (k 0.64, knee 13 dB, window 2.5 mm), G 46, DR 60.
- Zone: 30–38 mm, central 80 % of the width. Values: d = gray in dB minus local mean (2 × 2 mm), mean over frames 11–20 of the segment.

| segment | chain | σ, dB | skewness | dips < −10 dB, % | clipped, % |
|---|---|---|---|---|---|
| rest | no FA | 2.84 | −0.484 | 0.045 | 2.46 |
| rest | before_lcc | 2.84 | −0.460 | 0.033 | 2.16 |
| rest | after_gray | 2.89 | −0.469 | 0.033 | 1.04 |
| across 1 line/frame | no FA | 2.85 | −0.486 | 0.058 | 2.64 |
| across 1 line/frame | before_lcc | 2.42 | −0.332 | 0.002 | 1.46 |
| across 1 line/frame | after_gray | 1.98 | −0.174 | 0.000 | 0.06 |

- **At rest:** both orders keep the spatial speckle (2.84 / 2.89 dB vs 2.84 without FA). FA removes only temporal noise.
- **With motion:** after_gray smooths the speckle more (σ 1.98 vs 2.42 dB; dips 0.000 vs 0.002 %). Likely cause: after_gray compares frames after LCC. LCC shrinks differences by k = 0.64, so the same 2.34 dB threshold equals ≈ 3.7 dB of L. Fewer samples are marked "motion", and shifted speckle gets averaged (blur). before_lcc compares in L directly.
- This should be confirmed on the device (steps 2–4).

**Check 9 — frame time, live output thread** (edanlive, 200 frames at 33 frames/s, 4 threads; LCC return_bright, Detail DR 94, knee 13 dB):

| order | LCC | FA | given / computed / shown / skipped | frame avg / max, ms | FA part avg / max, ms |
|---|---|---|---|---|---|
| before_lcc | off | off / trad1 / trad2 / trad3 | 200 / 200 / 200 / 0 | 3.81 / 4.65 / 4.53 / 4.60 (max ≤ 6.96) | 0 / 0.38 / 0.37 / 0.37 |
| before_lcc | off | adaptive | 200 / 200 / 200 / 0 | 8.33 / 12.02 | 4.13 / 6.59 |
| before_lcc | on, 1.5 mm | off / trad1 / trad2 / trad3 | 200 / 200 / 200 / 0 | 5.97 / 6.47 / 6.44 / 6.48 (max ≤ 10.11) | 0 / 0.38 / 0.37 / 0.37 |
| before_lcc | on, 1.5 mm | adaptive | 200 / 200 / 200 / 0 | 10.19 / 13.49 | 4.17 / 6.55 |
| before_lcc | on, 2.5 mm | off / trad1 / trad2 / trad3 | 200 / 200 / 200 / 0 | 6.21 / 6.60 / 6.71 / 6.56 (max ≤ 14.61) | 0 / 0.38 / 0.38 / 0.38 |
| before_lcc | on, 2.5 mm | adaptive | 200 / 200 / 200 / 0 | 9.98 / 13.50 | 3.95 / 6.78 |
| after_gray | on, 2.5 mm | off / trad1–3 / adaptive | 200 / 200 / 200 / 0 | 6.12 / 6.18–6.31 / 6.99 | 0 / 0.23 / 1.07 |

- Offline (edantest, 4 threads) gives the same picture: before_lcc Adaptive 3.5–3.6 ms; Traditional 0.27–0.36 ms; a whole frame with LCC + Adaptive 8.1 ms (max 10.2).
- **Adaptive before_lcc costs ≈ 4 ms per frame**: the native grid has 5× more samples than the raster (796 800 vs 158 242). FrameAverager is single-threaded.
- The worst frame is 14.6 ms, against 30 ms between frames.

**Native FA (Shift+F2) unchanged:** fa_offline on REC-20261126-130101.
- fa_out.bin (303 075 456 bytes) is byte for byte the same with the new exe, the exe of 15.12b and the exe before 15.12.
- metrics.json differs only in the two run-time lines ms_avg / ms_max.

## 8. Other notes
- **Line endings:**
  - EdanChain.cpp/.h, ScDisplay.cpp and sampleDlg.h already had mixed endings: about 250 lines with a bare LF from earlier edits. sampleDlg.cpp got 4 more from this task.
  - All five are now pure CRLF. FrameAvg.*, ScDisplay.h, ScEdanPage.* and edanlive.cpp were pure LF and stay LF. sed -i was not used.
  - Cause: the helper C:\rx\tools\repl_util.py inserted a one-line replacement with LF. Fixed so it uses the dominant ending of the file. The helper is mine, outside rfdc_src; no copy was made.
- **Large intermediate files deleted** (≈ 1.5 GB):
  - dumps still60/motion100 (.efa/.efo2) and faref_old/new.bin;
  - to recreate: `tools\fa_order\fa_order.exe C:\rx\results\fa_order <dump folder>`, then `fa_offline.exe --float <file>.efa <file>.efo2`; faref via b_ref.bat.
- **Old helper builds still fail:** fatest.exe (tools\fa_offline\b.bat) and edantest_gl.exe (tools\edanlive\b.bat) do not link since the Edan chain was added (sources missing in their command lines). This is not new and does not affect the checks; I did not repair them.
- **"наш":** none in new code, ini or this report. The old comments in sampleDlg.cpp / ScDisplay.h / sampleDlg.h are unchanged (14 / 2 / 3, as before).

## Steps for Dmitry on the device (CIRS 040GSE first, then the neck)
1. Start C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe. Check that the RF source is Hilbert I+Q (RF Data tab). Press F4 (ScInterp output on), then F2 (Edan chain on).
2. Open the "Edan" tab (tabs at the top right of the window).
   - In the row "FA (Shift+F12), position:" choose **Adaptive** in the left list and **Before LCC** in the right list. A message and a beep confirm each choice.
   - F12: LCC on (knee mode return_bright).
3. Hold the probe still on the phantom, zone 30–40 mm.
   - Switch the right list Before LCC ↔ After gray a few times; each switch restarts the averaging.
   - On a still phantom FA must reduce only the temporal noise (flicker). Speckle grain must not change.
   - Read the status line of the tab: weight ≈ 0.14 at rest.
4. Move the probe slowly across (a few mm/s), then along the depth, in both positions.
   - Compare blur of the speckle and trails behind edges: by check 8, After gray should smear more.
   - Status line: the weight rises to 0.4–0.8 during motion.
5. With Before LCC: stop, press **Freeze**. Change Gain, DR, Detail DR, F12.
   - The grain must stay the same; the image only gets brighter or darker / more or less contrasty.
   - Status: "FROZEN: averaged frame (Adaptive, N frames) recomputed".
   - Press Shift+F12 while frozen: the image must not change; title "FA change applies after Run" + beep.
   - Press Run.
   - For comparison, the same with After gray: after the first change in Freeze the frame becomes one non-averaged frame (grainier).
6. **Cine:** after Freeze, scroll Cine. Look at the status line:
   - "FROZEN / Cine: I+Q frames shown one by one … (N)" — the SDK sends I+Q frames in Cine;
   - otherwise the image does not follow Cine.
   - Write down which of the two happens.
7. Make a short input + RF recording (as before) and send header.json. It should contain the blocks lcc, edan_fa (mode, order, grid, tau_adaptive_s, thr_adaptive_db, win_adaptive_mm, view) and device.
8. Optional: in sc_interp.ini [edan_fa] change thr_adaptive_db (e.g. 1.5 or 3.5), press F9 and repeat step 4.
