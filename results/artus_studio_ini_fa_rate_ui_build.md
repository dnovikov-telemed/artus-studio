# ArtUs Studio 15.12d: ini without hangs, FA at the acquisition rate, Detail DR per line density, muted dark UI (layers 1-2)

Task: `C:\rx\TASK_artus_studio_ini_fa_rate_ui.md`. Built 2026-12-16 14:39 (`build_edan.bat`: msbuild=0). All checks were done **with the probe disconnected**.
Tables: `C:\rx\results\ini_fa_rate_ui_vectors.txt`. Raw outputs: `C:\rx\results\ini_fa_rate_ui\`. Snapshots: `C:\rx\results\ui_dark2\`.

## What is done

| item | state | note |
|---|---|---|
| A1 ini writes off the main thread | **done** | 10 Gain passes: 0 watchdog reports, ScEdanApply mean 0.417 ms / max 2.487 ms, 1 ini key written per pass |
| A2 FA on every I+Q frame, own thread | **done** | FA frames / I/Q = 100.0 % and 0 dropped in all 16 rate/mode/grid rows; τ within 0.00 %; adaptive bitwise = fa_offline; Freeze bitwise (20 recomputes) |
| A2 optional σ comparison | partly | σ 30-38 mm is printed by edanlive (live vs Gain +6: diff 0.000-0.001 dB); no separate σ study |
| A3 Detail DR per density | **done** | High 86 / Medium 90 / Low 94; remembered per density; message + beep; header.json fields |
| A4 knee_mode=return_bright | **done** | the ini already had `return_bright`; flat and return_bright both survive a restart; final state return_bright |
| B layer 1 (system dark parts) | **done** | DWM title bar hr=0; DarkMode_Explorer / DarkMode_CFD applied; see list below |
| B layer 2 (custom draw trackbars, push buttons) | **done** | trackbars needed a different method than planned (see B) |
| B dark_ui=0 = system look | **done** | snapshots `dark0_*.png`; Remove() checked in dark_chain |
| B chain output bitwise at dark_ui 0/1 | **done** | raster, RenderFrame and display window pixels equal |
| B contrast table | **done** | muted red/green are 3.4-4.1:1 (below AA 4.5 for small text) - see B |

Not done / differences from the task text:
- The task says "High = current detail_dr (94)". The ini has `detail_dr=86` (set by Dmitry), so High = 86, Medium = 90, Low = 94.
- knee_mode needed no change: the ini already had `return_bright` (the log shows `flat` was set on 15.12 at 17:32 and 17:35, then return_bright).
- Tab headers and check-box squares stay as the system draws them (layer 3, not in this task). Group-box frames are classic (thin light lines).

## A1. ini writing without main-thread hangs

Cause of the hangs `hang_20261215-173600 / 180029 / 180455 / 180506 / 180821` (3.5 s, last point "ScEdanApply (Edan params, ini, title)"): every slider step rewrote ~50 keys of `sc_interp.ini` with `WritePrivateProfileString` on the main thread.

New module `sample\ScIniStore.h/.cpp` (namespace `ScIni`):
- `Put(section, key, value)` only stores the value in a pending map (under a mutex) and returns. A value equal to the last known one is not queued.
- A worker thread writes 1 s after the last change, or at once on `FlushSoon()` (slider released: `TB_ENDTRACK` / `TB_THUMBPOSITION`, Freeze), and synchronously on `FlushSync()` (F9, exit; waits up to 3 s).
- Before writing, the worker reads the key; if the file already holds the same text, nothing is written ("unchanged").
- `PutDefault` (constants) writes only if the key is missing. A wrong constant that Dmitry typed by hand is therefore no longer overwritten at every apply.
- Every flush logs `[INI] written N key(s), M unchanged, T ms (worker thread): [section] key=value ...`.

Save functions found and converted (all in `sampleDlg.cpp`): `ScEdanSaveIni`, `ScLccSaveIni`, `ScEdanFaSaveIni`, `ScFaSaveIni`, and the tint write in `OnScEdan` case 7. Constants in [edan] and [lcc] go through `PutDefault`; `threads` is a default; the obsolete `dir` key is deleted through the queue.
Left unchanged: `SaveUsgValues` / `WriteSettings*` (program settings ini, written only at exit) and `CApertureControls` (8 writes on button presses, not on slider drags).

Check (`tools\ini_ui_test\ini_ui_test.py a1`): the program ran without the probe; the Edan Gain slider (id 3104, 0..60 = 20..80 dB) was driven by `TBM_SETPOS` + `WM_HSCROLL(TB_THUMBTRACK)` over the whole range 10 times (610 steps), with `TB_ENDTRACK` at the end of each pass:

| measure | value |
|---|---|
| new watchdog reports (`hang_*.txt`) | **0** |
| main thread answer (WM_NULL, 80 probes during the passes) | mean 0.4 ms, max 0.8 ms |
| ScEdanApply calls / mean / max | 622 / 0.417 ms / 2.487 ms (pass 1 max 2.487, passes 2-10 max 0.568-1.320) |
| ini Put calls / queued / flushes / keys written | 32363 / 742 / 11 / 10 (one `[edan] gain=` per pass, 0.3-0.7 ms each, worker thread) |
| ini after exit | 12 sections before and after, none missing; only change `[edan] gain 45 -> 20` = last slider position 0 -> OK |

After the tests `gain` was set back to 45 and `detail_dr_low` to 94 (the values before the tests). The ini now equals `C:\rx\results\tmp_20261215d\sc_interp_before_ui_tests.ini` (no difference).

## A2. Frame averaging at the acquisition rate

Before: FA (before_lcc) ran in the output thread, which is capped at 60 frames/s, so at 150 frames/s only about every 2nd-3rd frame was averaged and τ depended on the display rate.

Now (`ScDisplay.cpp/.h`, `EdanChain::LevelL`):
- `OnIqFrame` puts **every** I+Q frame into a queue of 3 for the FA thread. When the queue is full, the oldest frame is dropped (counted as "FA dropped").
- The FA thread: `EdanChain::LevelL` (the same level L as `Render` gives to FA, with the iq_bias_fix bias) -> `EdanFa::ProcessL` with Δt = the real interval between frames -> stores the last averaged L.
- The output thread takes the last averaged L at the display rate: LCC -> x -> gray.
- Freeze is unchanged: the stored averaged L is re-rendered on Gain/DR/LCC changes. Frames that arrive later than 200 ms after Freeze are not averaged (Cine).
- after_gray stays in the output thread; the status says "(display rate)"; before_lcc says "(acquisition rate)".
- Status line on the Edan tab and in the log: `I/Q received N (to FA M), FA frames, FA dropped, displayed frames`.

Check `tools\fa_rate\fa_rate.exe` (recording 10.12, 20 frames 2075×384; Low grid = every 6th beam, 2075×64; LCC on, 4 threads, output max 60 frames/s):

| grid | rate | modes | FA frames / I/Q | dropped | level L ms avg/max | FA ms avg/max |
|---|---|---|---|---|---|---|
| 2075×64 | 150 | trad1/2/3 | 450/450 (100.0 %) | 0 | 0.58-0.60 / ≤1.55 | 0.05 / ≤0.33 |
| 2075×64 | 150 | adaptive | 450/450 | 0 | 0.59 / 2.19 | 0.61 / 1.18 |
| 2075×64 | 33 | all 4 | 100/100 | 0 | 0.95-1.13 / ≤2.19 | adaptive 0.90 / 1.62 |
| 2075×384 | 150 | trad1/2/3 | 450/450 | 0 | 2.01-2.11 / ≤5.71 | 0.28 / ≤0.60 |
| 2075×384 | 150 | adaptive | 450/450 | 0 | 2.02 / 2.69 | 3.43 / 5.37 |
| 2075×384 | 33 | all 4 | 100/100 | 0 | 2.14-2.35 / ≤4.50 | adaptive 3.26 / 3.70 |

- Displayed frames at 150 frames/s: 170-171 of 450 (the 60 fps cap).
- after_gray trad2 at 150: 171 Edan frames = display rate, as specified.
- In the first run of this task the 2075×384 adaptive row at 150 frames/s gave 413/450 (91.8 %, 37 dropped; FA 4.71 / max 6.53 ms). FA plus level L is about 5.5 ms against 6.7 ms between frames, so this combination is at its limit. The device gives 384 lines at about 33 frames/s, where there are no drops.
- τ at 150 frames/s (step of L 40 -> 60 dB, mean dt 6.66 ms): trad1/2/3 fit 16.00 / 27.00 / 50.00 ms; 63.2 % crossing 16.00 / 27.00 / 50.00 ms; deviation 0.00 % (limit 5 %).
- Adaptive: every FA-thread frame was dumped through the test hook `SetFaTap` (EFA2), 300 frames (64 lines, 150 frames/s) and 60 frames (384 lines, 33 frames/s). `fa_offline --float` gives **bitwise equal** output, 0 differing samples. Still / moving: 64 lines motion 0.56 % / 23.45 %, k 0.033 / 0.216; 384 lines motion 0.46 % / 90.12 %, k 0.141 / 0.443.
- Freeze (`edanlive`, trad1 / trad2 / trad3 / adaptive before_lcc): 5 recomputes each from the stored averaged L = offline render bitwise; the first equals the last live frame; the averaged L is unchanged. That is 20 recomputes, all OK. after_gray, off and LCC-off runs OK. `edantest`: all checks passed.

## A3. Detail DR per line density

- ini [lcc]: `detail_dr_high`, `detail_dr_medium`, `detail_dr_low` (and any other density that was used). Defaults: High = `detail_dr` (86), Medium = High + 4, Low = High + 8. Other densities (Medium S, Standard, Standard S) take the nearest; a tie goes to the denser one.
- Moving the Detail DR slider stores the value for the current density. On a density change the slider is set and the title shows `Detail DR <N> dB for <density> lines` with a beep (through the same `ScEdanApply` message path as other changes).
- `detail_dr` = the High value, so older builds still read a sensible value.
- header.json, lcc block: `line_density`, `line_density_value`, `detail_dr_by_density {high, medium, low}`, `detail_dr_note`.
- Test hook: `WM_APP+41` (`WM_MESSAGE_SC_TEST_DENSITY`) to the main window, wParam = SDK density value (Low 8, Medium 16, High 32). It calls the same function as a real density change.

Check (`ini_ui_test.py a3`): High 86 -> Low 94 -> Medium 90 -> High 86 (title and slider follow). On Low the slider was moved +2 steps -> 98 dB. High 86 -> Low **98** (remembered) -> Medium 90 -> Low 98. ini after exit: `detail_dr=86, detail_dr_high=86, detail_dr_medium=90, detail_dr_low=98` (set back to 94 after the test).

## A4. knee mode

`ini_ui_test.py a4`: list -> flat -> exit -> ini `knee_mode=flat` -> restart -> list shows flat (OK). Then return_bright -> exit -> ini `return_bright` -> restart -> return_bright (OK). Final ini: `knee_mode=return_bright`.

## B. Muted dark interface, layers 1-2

Palette in ini [display] (read at start and on F9; a bad value gives `ERROR` in the F9 message and the default stays):
`ui_bg 37,37,38; ui_ctl 51,51,55; ui_border 63,63,70; ui_text 200,200,200; ui_value 215,215,215; ui_accent 90,120,150`.
Program colours (red warnings, green OK lines) are muted: 60 % own colour + 40 % ui_text, no brighter than ui_value. Large value digits use ui_value.

What applied (log at start, `sc_interp.log`):
- DWM dark title bar (attribute 20): hr=0x00000000, applied.
- DarkMode_Explorer: 110 push buttons, 35 check boxes / radio buttons, 1 list box, 13 combo drop-down lists. Scroll bars: 0 found (none in the window).
- DarkMode_CFD: 13 combo boxes, 14 edit fields.
- Custom draw: 35 trackbars, push buttons.
- Classic (theme off): 14 group boxes (a themed group box ignores the text colour), 3 tab controls (bodies; headers are layer 3).
- 21 containers subclassed (WM_CTLCOLOR*, WM_ERASEBKGND, WM_NOTIFY).

What did not work as planned:
- **Trackbars:** the themed trackbar (comctl32 v6) sends only `CDDS_PREPAINT` and never the item stages (counted at exit: stage 0x1 = 60, items 0). The planned per-part drawing therefore did nothing. Now the whole trackbar is drawn at `CDDS_PREPAINT`: background ui_bg, ticks ui_border, channel ui_ctl with ui_border frame, thumb ui_accent (disabled: ui_border). Then `CDRF_SKIPDEFAULT` is returned. The per-part code stays for the case that items do come. No focus rectangle is drawn on trackbars.
- Classic group boxes draw their frame as thin light lines (visible on B Controls "Scanning Type", "TGC", "Cine"). Readable, but lighter than the rest.
- Exit diagnostics: the log line `[UI] dark interface at exit: messages handled ...` was added to show this kind of problem.

Snapshots `C:\rx\results\ui_dark2\` (whole main window, so the main window is in each):
`dark1_edan.png, dark1_b_controls.png, dark1_frame_averaging.png, dark1_rf_controls.png` (dark_ui=1) and the same `dark0_*.png` (dark_ui=0 = system look). They were taken with PrintWindow, because this session has no screen access (screen grab fails).

Chain output (`tools\dark_chain\dark_chain.exe`, live path through the ScOwnDisplay output thread, LCC on, FA off so the result does not depend on frame timing, 30 frames -> Freeze): raster hash, RenderFrame hash and display window pixel hash are **identical** for dark off -> `ScDarkUi::Apply` -> `ScDarkUi::Remove`. The display window has no child controls and is not subclassed.

Contrast (WCAG ratio):

| pair | previous dark (15.12b) | 15.12d | AA |
|---|---|---|---|
| text on background | 10.50 | 9.15 | 4.5 yes |
| value digits on background | 10.50 | 10.64 | 3.0 yes |
| text on push button | - | 7.52 | 4.5 yes |
| red warning 220,0,0 (muted 212,80,80) | 3.93 | 3.69 | 4.5 **no** (3.0 yes) |
| red 200,0,0 (muted 200,80,80) | 3.65 | 3.44 | 4.5 **no** (3.0 yes) |
| green 0,110,0 (muted 80,146,80) | 4.31 | 4.06 | 4.5 **no** (3.0 yes) |
| slider thumb ui_accent | - | 3.33 | 3.0 yes |

The muted warning colours are readable but below AA for small text; they were already below AA in 15.12b. If they look too dull on the device, the mix can be changed (60/40 -> 75/25).

## Files

Backups `.bak_20261215d` were made before editing (existing .bak files were not overwritten):
- `x64\Release\ArtUsStudio.exe` (991232 bytes) and `sc_interp.ini`;
- in `sample\`: sampleDlg.cpp/.h, ScDisplay.cpp/.h, EdanChain.cpp/.h, ScEdanPage.cpp/.h, ScDarkUi.cpp/.h, ScFaPage.cpp/.h, sample.vcxproj(.filters);
- in `tools\edanlive\`: edanlive.cpp, b.bat, edanpage.cpp, b_page.bat;
- `C:\rx\tools\repl_util.py`;
- `tools\ini_ui_test\ini_ui_test.py`.

New files:
- `sample\ScIniStore.h/.cpp` (added to sample.vcxproj);
- `tools\fa_rate\` (fa_rate.cpp, b.bat);
- `tools\dark_chain\` (dark_chain.cpp, b.bat);
- `tools\ini_ui_test\` (ini_ui_test.py, close_app.py, dbg_redraw.py).

Changed:
- sampleDlg.cpp/.h, ScDisplay.cpp/.h, EdanChain.cpp/.h, ScEdanPage.cpp/.h, ScDarkUi.cpp/.h (rewritten), sample.vcxproj;
- `x64\Release\sc_interp.ini`: comments plus palette keys in [display], comments plus `detail_dr_*` in [lcc].

Line endings:
- New sources are CRLF.
- Edited CRLF sources stay CRLF; bare LF count is 0 for sampleDlg.cpp/.h, ScDisplay.cpp, EdanChain.cpp/.h.
- ScDisplay.h and ScEdanPage.cpp/.h were already pure LF before this task (same in their .bak_20261215d) and were kept so. sample.vcxproj keeps its 2 old LF lines.

Notes:
- One slip against the rules: `sed -i` was used once on `tools\fa_rate\fa_rate.cpp`, my own new file of this task (then LF), to change `%s` to `%S` in the mode names. No source of the program was touched by sed. The file is now CRLF.
- The first fa_rate output with wrong mode names was moved to `C:\rx\results\tmp_20261215d\`; nothing was deleted.
- F9 now first waits for pending ini writes (`FlushSync`, up to 3 s), so a reload reads what is on screen.
- ArtUs Studio was started about 16 times for UI tests. The manifest asks for elevation, so the test used `__COMPAT_LAYER=RunAsInvoker`.
  - In no run did the log show acquisition (frames/s 0, I/Q 0). The probe was disconnected and nothing was scanned.
  - Every run ended with a normal close (SC_CLOSE, exit code 0).
  - After the first try (the test script stopped on a console encoding error), the program was closed the same normal way with `close_app.py`.

## Steps for Dmitry on the device (CIRS 040GSE)

1. Connect the L15-7H40-A5 probe, start ArtUs Studio, start B scanning on the phantom. The title bar and the panel are dark.
2. **Edan sliders:**
   1. Open the **Edan** tab.
   2. Drag **Gain** quickly from end to end several times, then do the same with **DR** and **Detail DR**.
   3. The image follows smoothly and there is no freeze.
   4. After releasing the slider, `sc_interp.log` has a line `[INI] [slider released] ScEdanApply ... mean ... max ...` and `[INI] written 1 key(s) ...`.
   5. No new `hang_*.txt` appears in `x64\Release`.
3. **FA at the acquisition rate (Low):**
   1. Open **B Controls** and set **Lines Density** to Low with the `<` button. The title shows `Detail DR 94 dB for Low lines` and there is a beep.
   2. Open **Edan**, set **FA** = Adaptive and position = **Before LCC**.
   3. The bottom status line shows `I/Q received N (to FA N), FA frames N, FA dropped 0`. FA frames should be about equal to I/Q received.
   4. The FA line ends with "(acquisition rate)".
   5. Hold the probe still: the speckle is calm.
   6. Move the probe: the image follows without smearing.
   7. Repeat with Traditional 2.
4. **Detail DR by density:**
   1. On **B Controls** switch Lines Density **High ↔ Low**. Each switch shows `Detail DR 86 dB for High lines` / `Detail DR 94 dB for Low lines` with a beep, and the Detail DR slider on **Edan** moves.
   2. Change Detail DR on Low, switch to High and back: the Low value is kept.
5. **knee mode:**
   1. Close the program (cross in the title bar) and start it again.
   2. On **Edan**, "knee mode" shows **return_bright**.
6. **Dark look:**
   1. Check the tabs **B Controls, Frame Averaging, Edan, RF Controls**: text readable, buttons and sliders dark, warnings muted red.
   2. The palette is in `x64\Release\sc_interp.ini`, section [display], keys `ui_bg ... ui_accent` (R,G,B).
   3. After editing it, press **F9**: the message ends with ` | [display]: ...`.
   4. `dark_ui=0` + F9 returns the system look.
