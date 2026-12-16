# ArtUs Studio: LCC (local speckle contrast) in the Edan chain — build report, 15.12.2026

Task: C:\rx\TASK_artus_studio_lcc.md. Program: C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe (build_edan.bat, msbuild=0, no new warnings).
Copies before editing: `<file>.bak_20261215` (none of these existed before): sample\EdanChain.h/.cpp, ScEdanPage.h/.cpp, ScDisplay.h/.cpp,
sampleDlg.h/.cpp, ScRecorder.h/.cpp, ScCompareWnd.cpp; tools\edantest\edantest.cpp, b.bat; tools\edanlive\edanlive.cpp, edanpage.cpp, b.bat, b_page.bat;
x64\Release\sc_interp.ini. Registry, TX, power, frequency, pulser, apodization: not touched (registry only read, KEY_READ).

## 0. Profiles
- sc_interp.ini [edan] `calib_dir=C:\rx\calib\active` (it holds 1 file now: calib_L15-7H40-A5_10MHz_P0_F18.csv). Default in code is also C:\rx\calib\active.
- P_cal is chosen only from calib_dir: `calib=` in ini is now a file name; a folder in it is ignored (message "folder ignored: profiles only from calib_dir").
- Calibration (CIRS) writes into calib_dir (sampleDlg.cpp, ScEdanCalib…: `m_edan_dir + "\\" + base + ".csv"`).
- T (target) is a full path: C:\rx\edan_chain\target_edan_L12-5HQ_F8-11.csv.
- edantest takes P_cal from the field `calib` of test_vectors.json (relative to the json folder):
  C:\rx\edan_chain\calib_stdapod_20261211\calib_L15-7H40-A5_10MHz_P0_F13.csv. The 4 old vectors pass (table below).

## 1. Where and how LCC is computed
- File: sample\EdanChain.cpp (EdanChain::Render), reference C:\rx\edan_chain\lcc.py.
- Place: after L = 20·lg(|I+jQ| + 0.5) on the native I/Q grid (2075 × 384), before x = L − P_cal + T.
- Box: w = nearest odd to sqrt(4σ²+1), σ = window_mm / 2.3548 / step. For window 1.5 mm: depth step 0.01925 mm → wz = 67, beam step 0.100 mm → wx = 13.
- Filter: 3 box passes along depth, then 3 across beams; running sums (O(N), independent of w); ring buffers; double accumulators.
- Compression: d = L − m; |d| ≤ knee → y = m + k·d, else y = m + sign(d)·(k·knee + |d| − knee); knee_db = off (≥ 99) → no knee.
- iq_bias_fix = 1: I, Q + 0.5 before L.
- Thread: the ScInterp output thread (ScOwnDisplay::ThreadProc), split into stripes over the Edan worker threads ([edan] threads = 4).

## 2. Timing

### 2a. edantest: the same code, 200 frames of the 10.12 recording, without the display (results\artus_studio_lcc_vectors.txt)
| LCC | threads | frame avg, ms | frame max, ms | LCC part avg / max, ms |
|---|---|---|---|---|
| off | 4 | 2.55 | 3.29 | — |
| on (box 67×13) | 4 | 4.85 | 8.10 | 2.20 / 3.54 |
| off | 2 | 3.27 | 5.71 | — |
| on | 2 | 6.97 | 11.23 | 2.80 / 5.26 |

Earlier runs of the same build gave an LCC part of 1.80–1.81 ms. The spread comes from this laptop (i7-1265U, power management).

### 2b. Live path with the output thread (tools\edanlive, 200 frames at 33 frames/s, results\lcc_live)
| threads | LCC | Edan frames computed / shown / skipped | frame avg / max, ms | LCC part avg / max, ms |
|---|---|---|---|---|
| 4 | off | 200 / 200 / 0 | 4.10 / 6.13 | — |
| 4 | on | 200 / 200 / 0 | 5.96 / 7.79 | 2.38 / 3.11 |
| 6 | on | 200 / 200 / 0 | 5.82 / 8.32 | 2.42 / 3.18 |
| 8 | on | 200 / 200 / 0 | 5.96 / 8.01 | 2.54 / 3.62 |

**Conclusion:**
- Frame rate does not drop: 200 of 200 frames are shown, 0 skipped; a frame takes about 6 ms against 30 ms between frames.
- The goal "≤ 2 ms on top" is met only in the bench (1.80–2.20 ms).
- In the live path the LCC part is 2.38 ms on average (max 3.11): **0.4 ms above the goal**. More threads do not help (6 and 8 threads are not faster).
- On the device, check the [PERF] / [EDAN] lines in the log (they now include "LCC x.xx / max y.yy ms, box WZxWX").

## 3. Test vectors (edantest, all OK, ИТОГ: ВСЕ ПРОВЕРКИ ПРОШЛИ)
Old vectors, LCC off: bitwise the same as before LCC.
| set | G | DR | exact | |diff| = 1 | max |diff| |
|---|---|---|---|---|---|
| G46 DR60 | 46 | 60 | 158242 / 158242 (100.000 %) | 0 | 0 |
| G46 DR96 | 46 | 96 | 158242 (100.000 %) | 0 | 0 |
| G50 DR66 | 50 | 66 | 158241 (99.999 %) | 1 | 1 |
| G60 DR66, TGC4 +27.5 | 60 | 66 | 158242 (100.000 %) | 0 | 0 |

LCC vectors (test_vectors_lcc.json, G46 DR60, raster 623×254 = 158242 px). Requirement: ≤ 1 level, ≥ 99 % exact.
| set | box wz×wx | exact | |diff| = 1 | max |diff| |
|---|---|---|---|---|
| k 0.68, knee 12, window 1.5, bias 0 | 67×13 | 158241 (99.999 %) | 1 | 1 |
| k 0.50, knee off, window 1.0, bias 0 | 45×9 | 158241 (99.999 %) | 1 | 1 |
| k 0.80, knee 6, window 2.5, bias 0 | 111×21 | 158240 (99.999 %) | 2 | 1 |
| k 0.68, knee 12, window 1.5, bias 1 | 67×13 | 158242 (100.000 %) | 0 | 0 |

Calibration test (20 frames): 0.000 dB difference against the file. Edan live path: ВСЕ ПРОВЕРКИ ПРОШЛИ (LCC off and on).

## 4. Interface (English labels)
- Edan tab, group "Speckle contrast (LCC):"
  - checkbox "LCC on  (F12)" and checkbox "iq_bias_fix";
  - sliders with large values: k 0.40–1.00 step 0.02 (0.68); knee, dB 3–30 step 1, last position "off" (12); window, mm 0.5–4.0 step 0.1 (1.5).
  - Snapshot: C:\rx\rfdc_src\tools\edanlive\edanpage_lcc.png (TGC sliders made shorter so the status fits).
- **A/B key: F12** (it was free). F12 switches LCC on/off:
  - large "LCC ON" / "LCC OFF" in the image for 1 s (yellow on black, drawn by the output thread);
  - message in the title and on the tab, plus a beep.
  - F12 also works in the comparison window.
  - If the Edan chain is off (F2), the message says LCC acts only in the Edan chain.
- LCC checkbox: same banner, message and beep. iq_bias_fix: message and beep.
- Sliders: message in the title with the new value, large digits on the tab. No beep on each slider step.
- Status of the tab and the title: "LCC ON (k 0.68, knee 12 dB, window 1.5 mm), box 67x13", "Compute … (LCC x.xx / max y.yy)"; title "| LCC ON" / "| LCC off".
- sc_interp.ini [lcc]: enabled=0, k=0.68, knee_db=12 (or off), window_mm=1.5, iq_bias_fix=0, k_min/k_max/k_step/k_default, knee_min/…, window_min/… (no constants in code except fallback defaults).
  - F9 reloads [lcc]: the title shows what changed. On wrong ranges the message starts with "ERROR in ini [lcc]", the old ranges are kept, and the error beep sounds.
- With enabled=0 the image is exactly the old one (old vectors bitwise).

## 5. Recording: header.json
- Input recording (header.json, ScRecorder) and RF recording (<name>.header.json) get the blocks:
  - `lcc`: {enabled, k, knee_db, window_mm, iq_bias_fix, box_widths: [wz, wx], consts}
  - `device`
- Block `device` (read on the main thread; for RF every 3 s and at the start of an input recording):

| field | source | status |
|---|---|---|
| probe, serial_number (index 0 and 1) | IProbe2::get_Name / get_SerialNumber | in code; check on device |
| frequency_hz, thi_mode | IUsgProbeFrequency3 (FREQUENCY3) | in code |
| pulse_period, tx_frequency_mhz_from_pulse_period | registry …\Probes Data\<probe>\Beamformer Udata\Frequencies\Frequency NNNN (read checked: 10 MHz → Pulse Period 7 → 1000/(8·12.5) = 10.000 MHz) | works |
| focus_mm | B_FocusGet() | in code |
| power_db, depth_mm, line_density (+name), b_gain, dynamic_range, icontrast, scan_type, compound_frames, compound_angle | IUsg… get_Current | in code |
| tgc: all points {value, pos, depth} | IUsgTgc CtlPointsCount / Current / CtlPointPos / PositionToDepth | in code |
| apodization {registry_key, file, path, sha256} + apodization_other_keys | registry "Apodization Filter"; SHA-256 by bcrypt | works: L15-7H40-A5 → apodL15L18.bin, SHA-256 F9A499D2…94630 |

- A missing value is written as "unavailable".
- **Not available:** which of the two keys "L15-7H40-A5" and "L15-7H40-A5,ver.2" the driver actually uses — the SDK does not report it. Both are written (apodization and apodization_other_keys).
- **Not checked without the device:** the SDK getters (probe, serial number, power, TGC and others). The code is built, but the values must be checked in a recording on the device.

## 6. Steps for Dmitry (on the device, CIRS 040GSE)
1. Start C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe, connect L15-7H40-A5, start scanning (B mode, CIRS phantom).
2. Set the RF source to Hilbert I+Q (as before for the Edan chain).
3. Press F4 (ScInterp output on), then F2 (Edan chain on). Title: "EDAN ON …".
4. Open the "Edan" tab (main tabs at the top).
5. Press F12. You should see large "LCC ON" in the image for 1 s, a beep, and "| LCC ON" in the title.
6. Press F12 again: "LCC OFF" + beep. Compare the speckle image.
7. Move the k / knee / window sliders on the Edan tab. The value is shown in large digits and in the title.
8. Look at the tab status, line "Compute: … (LCC x.xx / max y.yy)": the LCC part should be about 2–2.5 ms.
9. Make a short input recording and an RF recording (as before). Open header.json: the blocks "lcc" and "device" must be there. Send it to me to check the "unavailable" fields.
10. Settings: x64\Release\sc_interp.ini, section [lcc]. After editing, press F9: the title shows what changed.
