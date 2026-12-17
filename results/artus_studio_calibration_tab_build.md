# ArtUs Studio: Calibration tab, build report (TASK_artus_studio_calibration_tab.md)

Date: 17.12.2026. Build: `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`, msbuild=0 (`build_aci.bat`). There are no new compiler warnings in the new files.
Backups `*.bak_20261218`: sampleDlg.cpp/.h, ScDisplay.cpp/.h, sample.vcxproj (+filters), sample.rc, resource.h, ScAciPage.cpp/.h, AciChain.cpp/.h, `x64\Release\ArtUsStudio.exe.bak_20261218`, `x64\Release\sc_interp.ini.bak_20261218`, `tools\ini_ui_test\ini_ui_test.py.bak_20261218`, `tools\repl_util.py.bak_20261218`.
Not touched: registry, Transducer Configuration, apodization / TFC files, AGC. ArtUsStudio.exe was started only with `[test] no_device=1`. The key was removed afterwards (see 7.6).

## 1. Status

| Part | Status |
|---|---|
| Calculations (level with target exclusion, QC, positions, noise, lens echo, noise subtraction, penetration, Verify gray, -6 dB check, set index, profile choice and interpolation, active.json) | **done**, `sample\ScCalibMath.h/.cpp`, all offline checks pass (section 7) |
| Calibration tab (header, inputs, grid from the SDK values, counts and time, buttons, progress, status, Verify table) | **done**, `sample\ScCalibPage.h/.cpp`, snapshots in test mode (7.6) |
| Passes (Phantom / Air / Verify), forced settings, restore of all controls, Abort / Esc, set folder, CSV, summary.json, report.png, raw I+Q | **written and built, not run**: a run needs the device (section 9) |
| ACI chain: profile from the active set (exact / interpolation over focus and power / fallback), status line and header.json | **done**. Without active.json the old behaviour is unchanged: regression is bit-exact (7.5) |
| Optional: phantom pass simulated on recorded frames | **not done**. Measured instead: calculation time of one point (7.1b) |

## 2. What was built

**New files**
- `sample\ScCalibMath.h/.cpp`: calculations, no SDK dependency, also built into `tools\calib_test`.
- `sample\ScCalibPage.h/.cpp`: the tab window.
- `sample\ScCalibRun.h/.cpp`: the pass state machine (members of CsampleDlg).
- `tools\calib_test\`: calib_test.cpp, b.bat, ref_ph2_level.py, mask_png.py.

**Changed files**
- `ScDisplay.h/.cpp`: raw I+Q capture `StartGrab(skip, n, …)` / `TakeGrab`, and `WantsIq` also during a capture.
- `sampleDlg.h/.cpp`:
  - the tab is added as the last one (the indices of the other tabs do not change);
  - messages, the 200 ms tick, Esc;
  - while a pass runs, F2 / F4 / F9 / F12 are blocked with a message;
  - F9 also reloads `[calib]` and active.json;
  - `ScAciSelectCalib` uses the active set; `ScAciJson` has new keys;
  - on exit the program aborts a running pass first.
- `sample.vcxproj`: the three new .cpp files.
- `tools\ini_ui_test\ini_ui_test.py`: new step `calshots`.
- `tools\repl_util.py`: fix — new text with `\r\n` became `\r\r\n`. Three `#include` lines of sampleDlg.h had CR CR LF since the 16.12 and 17.12 tasks; they are repaired, and there are 0 `\r\r` now in all sources.

**Tab layout**
- Header:
  - probe;
  - serial number (`IProbe2::get_SerialNumber(0)`, else "unavailable");
  - `[aci] apodization_in_use`;
  - apodization keys with the first 12 characters of sha256 (from the device block of header.json);
  - Usgfw2 version;
  - file version of `artus.sys` (`1.0.8185.21524` on this PC).
- Inputs: phantom (CIRS 040GSE / Leeds custom / Other), room °C, comment.
- Grid (checkboxes):
  - frequencies: fundamental `get_Values` items (nThiMode 0);
  - 5 focuses: ini `[calib] focus_mm=8,13,18,25,32`, each changed to the nearest focal zone of the current focus set;
  - power: P0 = max of `get_Values`, plus the values nearest to P0-10 and to P0-6 (the -6 point is one point: 10 MHz or the nearest, High, focus nearest to 18 mm);
  - density: the `get_Values` items, High and Standard checked;
  - depth: the value of `get_Values` nearest to `[calib] depth_mm` (50).
- Positions 1–4, and raw frames per point and position (0/1/2/5/10/20, default 5).
- Counts line, e.g. test mode: "Phantom pass: 81 points x 3 positions = 243 recordings (10+20 frames each), about 15 min; raw I+Q: ~4.7 GB" (81 = 4 frequencies x 2 densities x 5 focuses x 2 powers + 1).
- Buttons: Phantom pass, Air pass, Verify, Abort (Esc), Continue, Make active.
- Progress line: "Phantom: point 7 / 81, position 2 / 3: recording 12 / 20 frames".
- Status line: red on an error.
- Active set line.
- Verify table: green (within 1 dB) or red cell for each point.

**Forced during a pass** (`ScCalForce`), all restored by `ScCalRestore`, which reads every value back and names any that did not come back:
- ACI chain off;
- B Standard (`SCAN_TYPE_NORMAL`, no compound);
- SDK post-processing off (`ForcePostprocOff`, includes FrameAvg);
- iContrast: the list value nearest to 0;
- RF source Hilbert I+Q (point 4);
- depth: the grid depth;
- RF window: full frame.

Saved and restored:
- frequency (FREQUENCY3);
- focus mode, set and the whole focus state;
- power, density, depth, scan type, iContrast;
- RF source and RF window;
- ACI (F2) and ScInterp output (F4).

Values are set only from the `get_Values` lists and the focal zones, and every set is read back. If a value is not accepted, the pass is aborted with a message.

**Pass sequence**
- Before each position (and before Air / Verify) the tab is opened with a prompt and a beep, then the pass waits for Continue:
  - "Position 1 / 3: probe on the phantom (CIRS 040GSE) with gel, hold it still, then press Continue";
  - "Move the probe to position k / 3 (shift sideways ~1 cm), then press Continue";
  - "Wipe the gel off, probe in air face up, then press Continue".
- Each point:
  1. set the controls;
  2. wait 0.6 s;
  3. skip 10 frames, take 20 (Verify: 5);
  4. calculate in a worker thread (0.85 s, 7.1b);
  5. QC. On a failure the point is repeated once, then it is kept as "QC failed".
- The pass is aborted, with the controls restored, when:
  - there are no frames for 30 s;
  - scanning stops or the mode changes;
  - a control is not accepted;
  - Esc or Abort is pressed.
- Every step gives a message in the tab, the window title and `sc_interp.log` (`[CALIB]`). The start, every prompt, the end and every error also beep.

**Set folder** `C:\rx\calib\<probe>\<serial or no_serial>\<YYYYMMDD_HHMMSS>\`:
- `calib_<probe>_<F>MHz_P<power>_F<focus>_<density>.csv`: `# ...` condition lines, then `z_mm,P_dB` every 0.25 mm.
- `index.csv`: probe, serial, apodization in use, created, phantom, plus one row per profile.
- `noise_<probe>_<F>MHz_<density>.csv`: `z_mm,N_dB,counts_per_component`; plus `..._layers_1mm.csv`.
- `lens_echo.csv`: one row per beam, and a median line per frequency and density.
- `parts\`: one profile per position, and the median before noise subtraction.
- `raw\*.iq`: text header line `SCIQ1 frames= samples= beams= dz_mm= dx_mm= z0_mm=`, then int16 [frame][I|Q][beam][sample].
- `summary.json`: conditions, device block (versions, apodization keys sha256), points with per-position QC, spread, noise, penetration, -6 dB check, Verify, log.
- `report.png`: P_cal and N, SNR with the 6 dB line and penetration, per frequency.

An existing folder is never used by a new pass. An Air pass right after a Phantom pass in the same program run goes into the same set, and its P_cal files are rewritten with the noise subtracted. The medians without the noise stay in `parts\`. Verify writes a new `verify_<time>.csv` into the verified set.
Before a Phantom pass the free disk space is checked (raw ~3.2 MB per frame at 40 mm depth).

**Active set and the ACI chain**
- **Make active** writes `C:\rx\calib\active.json` (probe → set folder). The previous file is first copied to `active.json.before_<time>`.
- `ScAciSelectCalib` with an active set, via `ScCal::Choose` / `Blend`:
  - the frequency (±1 kHz) and density must match exactly;
  - focus: linear interpolation between the neighbouring focuses;
  - power: linear in dB between the neighbouring powers;
  - outside the range: the nearest edge, with a note.
- Mismatch of probe, serial or `apodization_in_use` with the set → mode "not exact" and "WARNING: …".
- Otherwise the old single-CSV choice (fallback, with the reason).
- New header.json keys: `calib_mode` (exact / interpolated / not exact / fallback / ini), `calib_set`, `calib_weights` [{file, weight}], `calib_note`. The ACI status line shows the same text.

## 3. Choices made (please confirm)

1. **"Exclude beams deviating > 3 dB (1 mm smoothing)".**
   - Implemented: exclusion per cell (depth × beam). The level is averaged over 1 mm × 1 mm in intensity |Z|², then converted to dB. A cell is excluded when it differs by more than 3 dB from the median over beams of that average (smoothed 1 mm in depth). The median is then taken again over the remaining cells.
   - Why cells and not whole beams: a wire excludes only its own spot, not the whole beam.
   - Why intensity: averaging in dB is skewed to the dark side. In the first version it lifted the PH2 profile by +0.55 dB on average; in intensity the shift is +0.39 dB (7.3).
   - QC "excluded" counts cells at z ≥ 2 mm.
2. **Focus "5 evenly over the range".** The ini list `8,13,18,25,32` (the task defaults) is used, each value changed to the nearest focal zone, because the zone range is known only with the device. It can be changed in `[calib] focus_mm`.
3. **Frequencies:** only fundamental items (nThiMode 0) of `get_Values`. All items are written to the log.

## 4. ini [calib]

Written by the program (defaults only if missing; the choice is kept):

| Key | Value |
|---|---|
| `dir` | `C:\rx\calib` |
| `depth_mm` | 50 |
| `positions` | 3 |
| `raw_frames` | 5 |
| `skip_frames` | 10 |
| `frames` | 20 |
| `verify_frames` | 5 |
| `excl_db` | 3 |
| `qc_corr_min` | 0.99 |
| `qc_excl_max` | 0.1 |
| `qc_env_max` | 0.5 |
| `focus_mm` | `8,13,18,25,32` |
| `focus_on`, `power_on`, `densities`, `freq_off` | checkbox states |
| `phantom`, `temperature_c`, `comment` | inputs |

## 5. Points to know before the device run

**QC "excluded < 10 %" fails on a real CIRS 040GSE view.** On the recording `recordings\ELEV1\ArtUs_20261210\16.30.17_..._focus13_..._Hilbert.bin` (20 frames, the same probe) Level excludes 16.4 % of the cells (calib_test 1b). Picture: `results\calibration_tab\elev1_excluded_cells.png`.

| Depth band, mm | Excluded |
|---|---|
| 0-5 | 7.5 % |
| 5-10 | 4.8 % |
| 10-15 | 13.8 % |
| 15-20 | 19.4 % |
| 20-25 | 12.4 % |
| 25-30 | 27.4 % |
| 30-35 | 28.7 % |
| 35-40 | 17.6 % |

What is excluded:
- (a) the cyst at ~12–17 mm (correct);
- (b) strips ~2.5 mm wide at both array edges: the edge beams are > 3 dB darker than the median;
- (c) coarse speckle below ~25 mm, where 1 × 1 mm holds few speckle cells.

On pure synthetic speckle only 1.4–1.9 % of the cells are excluded (7.1a).

Consequence: with `qc_excl_max=0.1` most points will be repeated once and then marked "QC failed". The profile is still written, but the pass takes ~2× longer.

Options, your choice:
- (1) set `qc_excl_max=0.25` in the ini (no rebuild);
- (2) leave out ~3 mm at each array edge from the profile and the QC;
- (3) use a depth-dependent threshold.

**The exclusion raises the level against the old lateral median** by +0.39 dB on average on PH2 (max 0.94 dB at 21.75 mm, 7.3), and by +0.49 dB on ELEV1 (max 1.58 dB at 15.75 mm, the cyst). The new 10 MHz profile will therefore be ~0.4–0.5 dB above `C:\rx\calib\active\calib_L15-7H40-A5_10MHz_P0_F18.csv`, mostly from the edges and the cyst (device step 5).

**Raw data:** 5 frames × 81 points × 3 positions ≈ 4.7 GB at 50 mm (shown on the tab). With 0 nothing is saved.

## 6. Speckle limit of one calibration (for planning)

With 3 positions the random speckle error of one set is rms 0.14 dB, with peaks up to 0.50 dB over 2–39 mm (synthetic speckle with ~540 independent cells per 1 mm layer and position, 7.1b). It falls with 1/√positions. The method itself has no bias: the mean of 16 sets is within 0.12 dB. The ≤ 0.2 dB requirement is therefore met for the bias and for the effect of the targets, but not for one realization of speckle.

## 7. Checks without the device

All in `results\calibration_tab\calib_test.txt` (`tools\calib_test\calib_test.exe`, exit code 0, "RESULT: ALL CHECKS PASSED (failures 0)").

### 7.1 Synthetic phantom (item 7.1)

Setup:
- P(z) = 48 − 0.45 z + 3 sin(z/6) dB, complex speckle, noise 1.3 counts, 20 frames 2075 × 384, 3 positions.
- Targets:
  - wire column +25 dB at 5…35 mm in every position (the same depths, as in the phantom);
  - one anechoic cyst per position (15 / 25 / 33 mm);
  - disks +10 dB (position 2) and +6 dB (position 3).
- The "known P" is the task's level 20 lg(|Z| + 0.5) of that speckle with the noise. The +0.5 adds up to 0.12 dB at 32 mm, which is part of the defined level.

| Check | Result | Limit |
|---|---|---|
| Target cells excluded (positions 1/2/3) | 94.1 / 98.4 / 97.0 % | — |
| Speckle cells excluded | 1.4 / 1.9 / 1.7 % | — |
| QC (corr, excluded, envelope max) | ok: 0.9999, 2.3–5.5 %, 27–34 % FS | > 0.99, < 10 %, < 50 % |
| a) effect of the targets on the 3-position profile (same speckle without targets as reference), max 2–39 mm | **0.168 dB** with exclusion, 0.483 dB without | ≤ 0.2 dB: OK |
| b) known P(z) vs recovered, mean of 16 independent sets, max 2–39 mm | **0.123 dB** (mean offset +0.036 dB with, +0.039 dB without exclusion) | ≤ 0.2 dB: OK |
| One set (random speckle error) | rms 0.143 dB, max up to 0.502 dB | see section 6 |
| c) the task case as one realization | rms 0.146, max 0.470 dB; the same speckle without targets: also max 0.470 → all of it is speckle | — |
| d) hard case: the same +6 dB disk in all 3 positions | max 0.556 dB with, 1.173 dB without exclusion | information |
| 1b) real CIRS frames: time of one point | level + QC 0.85 s, noise + lens 0.04 s (this PC, one thread) | — |

### 7.2 Noise on NOISE2 (item 7.2)

C++ `ScCal::Noise` compared with NOISE-2 (`recordings\NOISE2\code\noise_air.py`, rerun today → `results\tmp_20261217\noise_air_ref.txt`).

| Recording | 0–6 mm, counts/comp | NOISE-2 | Diff | 33–39 mm | NOISE-2 | Diff | < 1 count | Lens echo median |
|---|---|---|---|---|---|---|---|---|
| 10 MHz | 1.310 | 1.30 | +0.8 % | 3.306 | 3.30 | +0.2 % | none | 72.7 dB |
| 13.3 MHz | 1.031 | 1.01 | +2.1 % | 2.641 | 2.65 | −0.3 % | 0.46–2.19 mm (noise_air.py: 0.46–2.19 mm, 13 samples) | 67.4 dB |

All within 5 %: OK.

### 7.3 Profile on PH2 (item 7.3)

`recordings\PH2\ArtUs_20261216\` (3 frames, Leeds). Reference: `tools\calib_test\ref_ph2_level.py` (L = 20 lg(|I+jQ| + 0.5), lateral median per frame, median of frames, uniform 1 mm with reflect, 0.25 mm) → `results\tmp_20261217\ph2_ref_level.csv`.

| Variant | Max difference to the reference, 2–39 mm | Mean |
|---|---|---|
| C++ without exclusion | **0.0000 dB** (limit 0.1 dB: OK) | 0.0000 |
| C++ with exclusion (excluded 15.4 % of cells) | 0.941 dB at 21.75 mm | +0.386 dB |

Exclusion − reference every 2 mm, 2…36 mm (dB):

| Depth, mm | 2 | 4 | 6 | 8 | 10 | 12 | 14 | 16 | 18 | 20 | 22 | 24 | 26 | 28 | 30 | 32 | 34 | 36 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Difference | +0.08 | +0.09 | +0.11 | +0.24 | +0.25 | +0.07 | +0.40 | +0.42 | +0.65 | +0.41 | +0.69 | +0.13 | +0.69 | +0.46 | +0.44 | +0.63 | +0.37 | +0.34 |

The 3 PH2 frames are 3 different views (correlation 0.22), so the frame QC does not apply to them.

### 7.4 Profile choice and interpolation (item 7.4)

Test set: profiles with the value 1000 + 10·focus + power, so a blend must give exactly 1000 + 10·focus_used + power_used.

| Case | Request (MHz, density, focus, power) | Result (mode, files and weights) | Value | Check |
|---|---|---|---|---|
| exact | 10 High 18 0 | exact: F18 P0 1.000 | 1180 | OK |
| between focuses | 10 High 15.5 0 | interpolated: F13 0.5 + F18 0.5 | 1155 | OK |
| between powers 0 / −10 | 10 High 13 −4 | interpolated: P−10 0.4 + P0 0.6 | 1126 | OK |
| between powers 0 / −6 (F18 has −6) | 10 High 18 −3 | interpolated: P−6 0.5 + P0 0.5 | 1177 | OK |
| focus and power | 10 High 10.5 −5 | interpolated: 4 files × 0.25 | 1100 | OK |
| focus outside (40 mm) | 10 High 40 0 | interpolated: F32 1.0 + note "edge 32 used" | 1320 | OK |
| power outside (+3 dB) | 10 High 25 3 | interpolated: P0 1.0 + note "edge 0 used" | 1250 | OK |
| one focus only (Standard) | 10 Standard 13 0 | interpolated: F18 1.0 + note | 1180 | OK |
| frequency not in the set | 13.3 High 18 0 | fallback | — | OK |
| density not in the set | 10 Low 18 0 | fallback | — | OK |
| no active.json / probe not in it | — | no set → fallback | — | OK |

Also checked: index.csv written and read back; active.json set, replaced and read.

### 7.5 Old chain vectors without active.json (item 7.5)

Results in `results\calibration_tab\regression\`. There is no `C:\rx\calib\active.json`; the program log says "Active set: none … (fallback)".

| Check | Result |
|---|---|
| acitest | ALL CHECKS PASSED (0 errors); vs aci_rename only the timing table (ms) differs |
| acilive, 7 runs | 7 × "ВСЕ ПРОВЕРКИ ПРОШЛИ", rc=0; 0 lines differ from aci_rename after the same normalisation as in the last task |
| fa_rate | ALL CHECKS PASSED; only the real-time rows (rates, ms, frames counted live) differ |
| fa_offline --float on the new recordings | BITWISE EQUAL (300 and 60 frames) |
| dark_chain | BITWISE EQUAL (raster, RenderFrame, window pixels) |

Tool builds after the ScDisplay change: acitest, acilive, fa_rate, dark_chain, calib_test build=0. The acilive "gl" part gives build_gl=2, as before (known since 16.12).

### 7.6 Tab snapshots in test mode (item 7.6)

`[test] no_device=1` was appended to `x64\Release\sc_interp.ini`, `ini_ui_test.py calshots` was run, then the key was removed.
- After the run the ini differs from the copy made before the test (`results\calibration_tab\ui\sc_interp.ini.before_test`) only by the new `[calib]` section (20 lines, CRLF).
- The test mode was confirmed in the log; acquisition: no; watchdog reports: 0; exit code 0.
- During the first attempt the script stopped on a console encoding error while the program stayed open. It was closed normally (CloseMainWindow, log "exit" 19:13:30, no scanning: Usgfw2 not opened).

Snapshots (dark theme), `results\calibration_tab\ui\`:
- `dark_calibration.png`: the tab;
- `dark_calibration_phantom_testmode.png`: after Phantom pass;
- `dark_calibration_grid_8mhz_off.png`: 8 MHz unchecked.

Behaviour in test mode (`calshots_console.txt`):
- the tab is index 10 of 11;
- Phantom pass / Air pass / Verify → title and red status "… not started: test mode (ini [test] no_device=1) - no device" + beep;
- Abort → "Abort: no pass is running";
- 8 MHz off → 61 points, on again → 81 (back): OK;
- `[calib]` was written at exit.

The first version of the tab cut off the Comment field, the Depth line and the Raw list. The layout was fixed and the snapshots taken again.
Not seen in a snapshot: the Verify table with rows (needs Verify data from the device).

### 7.7 Other checks
- «наш»: 0 in all new and changed files (it appears only in old `.bak` files).
- CRLF: all new and changed sources are CRLF, 0 `\r\r`.

## 8. Not done / open
- The passes were not run (device). Not exercised:
  - the state machine;
  - SDK control setting and restore;
  - the set files;
  - report.png;
  - the Verify table with data.
- Optional simulation of a phantom pass on recordings: not done.
- No reader for `raw\*.iq` yet (the format is in its text header line). I can add one to `tools\calib_test` when needed.

## 9. Device steps for Dmitry

Preparation (each time):
1. Start `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe` as usual. The probe L15-7H40-A5 must be connected, and B mode must be scanning (Freeze/Run → Run).
2. Open the **Calibration** tab: it is the last tab of the strip at the top right. Press the ▶ arrow at the right end of the strip until "Calibration" is visible, then click it.
3. Check the header (probe, serial number, apodization in use, keys) and that the grid shows the device values: frequencies in MHz, focuses in mm, power in dB, densities, depth. The line "Grid shows the expected values" must be gone.

**Step 1: short trial (1 frequency × 2 focuses × 2 powers, 1 position).**
1. In the grid:
   - Frequency: leave only 10 MHz checked.
   - Focus: leave only 13 mm and 18 mm.
   - Power: P0 and P0-10 checked, the third box unchecked.
   - Density: only High.
   - Positions: 1. Raw: 1.
   - The counts line must show "4 points x 1 positions".
2. Choose Phantom "CIRS 040GSE", enter the room temperature.
3. Put the probe on the CIRS 040GSE with gel.
4. Press **Phantom pass** → beep and "Position 1 / 1: probe on the phantom …" → press **Continue**.
5. Watch "Phantom: point k / 4 …". At the end:
   - message "Phantom pass done … profiles in C:\rx\calib\L15-7H40-A5\<serial>\<time> … noise not subtracted (run Air pass)" + beep;
   - a second part of the message: "all controls restored …".
6. Check that the B Controls tab shows your earlier frequency, focus, power, density and depth again.
7. Send me the status lines, or `summary.json` of the set (corr, excluded %, envelope % for each point).

**Step 2: Air pass at 10 MHz** (same grid as step 1).
1. Press **Air pass** → "Wipe the gel off, probe in air face up, then press Continue".
2. Wipe the probe, hold it in air face up, press **Continue**.
3. The message shows the noise at 0-6 mm (expected about 1.30 counts per component, as NOISE-2).
4. The same set gets `noise_*.csv` and `lens_echo.csv`, and its calib CSVs are rewritten with the noise subtracted.

**Step 3: full pass on CIRS 040GSE.**
1. Grid:
   - all frequencies, all 5 focuses, all 3 power boxes;
   - density High and Standard;
   - Positions 3; Raw 5 (about 4.7 GB; choose 0 if not wanted).
2. Press **Phantom pass**. Before each of the 3 positions answer the prompt with **Continue** (shift the probe sideways about 1 cm between positions).
3. Then press **Air pass**: wipe the gel, probe in air, **Continue** (8 points).
4. If a QC message "QC failed … excluded … %" comes at most points, see section 5 (`qc_excl_max`).
5. Esc or Abort stops at any time; the controls are restored.

**Step 4: Make active and Verify.**
1. On the Calibration tab press **Make active**. The message "Active set for L15-7H40-A5: …" appears, and the Active set line shows the folder.
2. Open the ACI tab: its status line shows "P_cal: … (active set: exact: …)" or "interpolated: …".
3. Back on the Calibration tab press **Verify** → "Verify: probe on the phantom …" → put the probe on CIRS 040GSE, press **Continue**.
4. The table fills with a green row (within 1 dB) or a red row for each point. The table is also saved as `verify_<time>.csv` in the set.

**Step 5: comparison with the old profile.** Tell me the set folder. I compare `calib_L15-7H40-A5_10MHz_P0_F18_High.csv` with `C:\rx\calib\active\calib_L15-7H40-A5_10MHz_P0_F18.csv`. Expected: about +0.4…0.5 dB from the target and edge exclusion (section 5), plus the noise subtraction at depth.

**Step 6 (optional): Verify on Leeds.**
1. Phantom "Leeds custom".
2. Probe on the Leeds phantom.
3. Press **Verify** → **Continue**. It uses the active set; the result goes to `verify_<time>.csv`.

## 10. Questions
1. QC excluded-cells limit for CIRS 040GSE: 10 % as in the task, or `qc_excl_max=0.25`, or leave out ~3 mm at each array edge (section 5)?
2. Exclusion per cell with intensity averaging (section 3.1): is this reading of "beams deviating > 3 dB" acceptable?
3. Raw I+Q default 5 frames per point and position (~4.7 GB per full pass): keep it?
