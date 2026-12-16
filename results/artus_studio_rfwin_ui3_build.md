# ArtUs Studio — TASK_artus_studio_rfwin_ui3.md, build report (16.12.2026)

Built: `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`, msbuild=0 (build_edan.bat, last build 19:29).
Backup before the first build: `ArtUsStudio.exe.bak_20261216`. Source backups: `*.bak_20261216` next to each changed file (sampleDlg.cpp/.h, ScDarkUi.cpp/.h, ScInterp.cpp/.h, sample.rc, sc_interp.ini, ini_ui_test.py, dark_chain.cpp, WISHLIST).
Line endings: CRLF files stay CRLF (sampleDlg.cpp 14589/14589 lines, ScDarkUi.cpp 804/804, sample.rc 830/830, new ScRfWin.h 50/50); LF files stay LF (ScInterp.cpp/.h, 0 CR). No `sed -i` used.
Registry, TX, power, frequency, pulser, apodization: not touched.

## Device safety

- The ArtUs USB device was present on this computer (USB\VID_FFFF&PID_343B), so I could not tell whether the probe was disconnected. Dmitry's 19:08 log shows scanning starts about 16 s after launch when the probe is attached.
- Therefore every launch for this task used a **temporary test key** `[test] no_device=1` in sc_interp.ini: the program does not open Usgfw2 at all, logs `[TEST] ini [test] no_device=1: Usgfw2 not opened`, and shows "TEST MODE: ini [test] no_device=1 - the device is not opened" in the title with a beep. The test script refuses to continue (closes the program at once) if that log line is missing.
- All launches: "acquisition: no", exit code 0, 0 new watchdog reports. **The device never scanned.**
- The `[test]` section is removed again. sc_interp.ini now differs from its backup only by the new `ui_text_disabled` line (diff checked).
- The code for the key stays (harmless: without the key nothing changes).

## 1. RF window = full frame while ACI (F2) is on — DONE (not checked on the device)

New `sample\ScRfWin.h`:
- full window = all lines of `LinesRange`, depth from the `DepthsRange` minimum to the current depth (B depth control);
- frame check: warns if the I+Q frame has fewer lines than the full frame, or reaches less than the current depth minus 1 mm.

`ScRfWinEnsure(why)` in sampleDlg.cpp is called on F2 on, and on the slow tick (at start, and whenever the window differs from the full one: scan type, angle, compound frames, depth, density, probe change).
- It works only when ACI is on, not in Freeze, and only when there is an RF window object and a data view.
- If the window differs from the full one: `SetWindow`, read back, then:
  - message "RF window set to full frame: lines a..b, depth 0..D mm (reason; was …)" plus a beep and a `[RFWIN]` log line;
  - at start the message adds ", saved in the program ini - ignored while ACI is on".
- If the SDK refuses: error message "RF window: the SDK did not accept the full frame …". The same target is not retried until the window changes (no message flood).
- ACI off: nothing changes, the manual RF window works as before.
- The program ini (`ArtUsStudio_xxxx_xxxx.ini`, rf_window_*) is written by the existing code from the current SDK window (sampleDlg.cpp:5380-5391), so after F2 it holds the full window.
- Edan status line now has "RF window: lines a..b, depth c..d mm (full frame)" or "- NOT the full frame (…)", plus "WARNING: …" when the I+Q frame is smaller than the depth or the line count.

Check: `tools\rfwin_test` — 9 window cases and 5 frame-warning cases, ALL OK (`results\rfwin_ui3\rfwin_test.txt`). It includes the 16.12 fact "DepthsRange 0..20 at depth 40 → I+Q 1036 x 384 reaches 19.9 mm", which now gives a warning.
Not checked: the real SDK call (needs the device).

## 2. Log rotation — DONE

At start, the previous `sc_interp.log` (if it is not empty) moves to `x64\Release\logs\sc_interp_<YYYYMMDD_HHMMSS>.log`, and the new log starts empty.
- Time comes from the first log line, date from the file time; a log that crosses midnight is handled.
- If the name exists, `_2`, `_3` … is added. If the move fails, the file is copied; if that also fails, a separator line is used.
- The log's first line says what happened (`[LOG] previous log moved to …`).

Check: `tools\logrot_test`, 6 cases ALL OK (`results\rfwin_ui3\logrot_test.txt`). In the program: Dmitry's 19:08 session log is now `x64\Release\logs\sc_interp_20261216_190804.log`. A safety copy is in `results\tmp_20261216\sc_interp_1908_before_rfwin_ui3.log`. The other files in logs\ are from my test launches.

## 3. Disabled controls visible (dark_ui=1) — DONE

- ini `[display] ui_text_disabled=130,130,135`, read with the other palette keys.
- Disabled text in 130,130,135:
  - radios and check boxes: own drawing, mark in the disabled colour;
  - static labels: own painting, because Windows draws them engraved;
  - push buttons.
- Disabled push buttons have a ui_bg fill and a ui_border frame.
- Snapshots: `results\ui_dark3\dark1_disabled_*.png` — 15 controls were disabled from outside by the test script (EnableWindow).

Contrast (WCAG 2, `results\rfwin_ui3\contrast.txt`):

| text | on ui_bg 37,37,38 | on ui_ctl 51,51,55 |
|---|---|---|
| ui_text 200,200,200 | 9.2:1 | 7.5:1 |
| ui_value 215,215,215 | 10.6:1 | 8.7:1 |
| ui_text_disabled 130,130,135 | 4.0:1 | 3.3:1 |
| ui_accent 90,120,150 | 3.3:1 | 2.7:1 |

## 4. Truncated labels — DONE (25 labels in sample.rc)

The program now checks every label, check box and button 3 s after start, using the control's own font, and logs `[UI] texts check: …` once. Before: 27 of 319 texts did not fit (`results\rfwin_ui3\clipped_before.txt`). After: 2 of 319 (`clipped_after.txt`), both in the Russian diagnostic status lines at the bottom (long dynamic text, not a dialog label; left as is).

Widened in sample.rc (dialog units, width before → after):

| dialog | label | width |
|---|---|---|
| B Controls | Frames Num.: | 46 → 48 |
| B Controls | Compound Subframe: | 70 → 73 |
| B Controls | Steering Angle: | 50 → 55 |
| B Controls | View Area: | 36 → 40 |
| main window | Frame (current/total): | 72 → 73 |
| Channel data | B mode frames / Channel data frames: | 124 → 132 |
| Channel data | Transmit controls: | 58 → 64 |
| Recording | Save frames (from cine to memory): | 116 → 124 |
| Settings | Required cine size, MB: | 75 → 77 |
| Settings | Current cine size, MB: | 71 → 76 |
| Settings | Max allowed cine size, MB: | 86 → 92 |
| TX pulses | Half Periods [pulses]: | 69 → 71, x 13 → 10 |
| TX pulses | Half Period [ns]: / Pulse Current [A]: | 53 → 58 / 59 → 63, x 13 → 10 |
| TX pulses | Half Width [ns]: / First Half Polarity: | x 13 → 10 only (kept aligned) |
| Aperture | Custom Focusing Delays: | 81 → 86 |
| Aperture | Arbitrary Scanning Beams: | 86 → 91 |
| AGC | AGC (mm, code) | 53 → 58 |
| About | Version / Manufacturer / Address / Phone / Fax / Internet page / Information / Support | +11 … +17 each |

"Frames Num.:" and "Compound Subframe:" could only grow up to their value fields (49 and 75 units to the right). They now fit, with 1–2 units to spare.
In the TX pulses dialog, the labels moved 3 units left instead of overlapping the edit fields. Only label positions and sizes changed; no TX values or controls changed.

## 5. Dark layer 3 — DONE

- Group boxes: frame ui_border, caption ui_text on ui_bg, interior filled.
  - This fixes the white "Scan Mode:" and "Cine" boxes in the main window, which happened because of WS_CLIPCHILDREN.
- Tab controls:
  - strip ui_bg, tabs ui_ctl with a ui_border frame;
  - selected tab with a 3 px ui_accent bar and ui_value text;
  - the scroll arrows (up-down) are drawn dark, with unavailable directions grey.
- Check boxes and radio buttons: field ui_ctl, frame ui_border (ui_accent when hot), mark ui_accent.
- dark_ui=0: none of this is installed — full system look (`results\ui_dark3\dark0_*.png`).
- Exit statistics of one run: 64 check/radio draws, 26 group-box paints, 13 tab paints, 5 up-down paints, 5 disabled statics.

## 6. WISHLIST — DONE

Three lines were appended to `C:\rx\WISHLIST_artus_studio.md`; the existing lines are unchanged (diff: only lines 7–9 were added):
- Cine with averaged frames;
- blind test of Low / Medium densities;
- the "Compound is not supported in ACI yet" message.

The message itself is **not** implemented in code. The task allowed it as a wishlist item until the compound task.

## 7. Checks

| check | result | file |
|---|---|---|
| image bitwise at dark_ui 0 / 1 / 0 again (dark_chain, now also with a group box, tabs with arrows, disabled radio / button / label) | BITWISE EQUAL (raster, RenderFrame, window pixels) | results\rfwin_ui3\dark_chain.txt |
| edantest (11 vectors etc.) | ALL CHECKS PASSED (0 errors); all vector lines identical to 15.12d, only timing tables and the dump path differ | rfwin_ui3\edantest.txt |
| edanlive, 7 runs (FA trad1/2/3/adaptive/off, LCC on/off, Freeze) | each "ALL CHECKS PASSED", 56 OK lines as on 15.12d; sigma values differ by up to 0.01 dB because the live frame where Freeze happens depends on timing | rfwin_ui3\edanlive_runs.txt |
| fa_rate | ALL CHECKS PASSED; the adaptive 384 lines at 150 fr/s stress line drops 15 of 450 frames (stress only, as before) | rfwin_ui3\fa_rate.txt |
| fa_offline --float on adaptive_64_150 and adaptive_384_33 | BITWISE EQUAL (300 and 60 frames) | rfwin_ui3\fa_rate_offline.txt |
| rfwin_test / logrot_test | ALL OK | rfwin_ui3\ |
| snapshots dark_ui=1 and 0, normal and with disabled controls; main window plus the Edan, B Controls, Frame Averaging and RF Controls tabs | 16 PNG | results\ui_dark3\ (earlier versions in old\) |

## Questions for Dmitry

1. At Low density, is `LinesRange` 0..63 or still 0..383? If it is 0..383, the "fewer lines" warning would be false at Low (the frame check compares with LinesRange).
2. Does the SDK accept the full window when `DepthsRange` is narrower than the depth (as at 16.12, 0..20 at 40 mm)? If not, you will see "the SDK did not accept the full frame" — please send the log line `[RFWIN]`.
3. The commit from TASK_git_repo_setup (CLAUDE.md + results\git_repo_setup.md) was blocked by the permission check and is still not committed. I left both out of this commit. Please commit them yourself:
   `! cd C:/rx && git add CLAUDE.md results/git_repo_setup.md && git commit -m "TASK_git_repo_setup.md: git rule in CLAUDE.md, setup report"`
4. `recordings/PH2/` (today's recordings) shows up as untracked in git; .gitignore lets part of it through. It is not in my commit. Should recordings be excluded completely?

## Device steps for Dmitry

1. Connect the probe; put the CIRS 040GSE phantom in place.
2. Start `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`.
3. In the title or status, look for "previous log moved to …logs\sc_interp_…log". In Explorer, check that `x64\Release\logs\` has the previous log, and that the new `sc_interp.log` starts with today's start.
4. Press **F11** if the Edan tab is not shown, open the **Edan** tab and press **F2** (ACI on). You should hear a beep and see "RF window set to full frame: lines 0..383, depth 0..20 mm" (the numbers follow your depth). The Edan status shows "RF window: … (full frame)" and no WARNING.
5. Open the **B Controls** tab and press **B Compound**; then press **B Standard** again. Each change → the message "RF window set to full frame … (scan type / compound / … changed the window)" + beep.
6. Set the depth to 20 mm, then to 40 mm. After each change, check the message and that the Edan status shows an I+Q frame covering the depth (about 2075 points at 40 mm), with no WARNING.
7. Press **F2** again (ACI off). Change the RF window on the **RF Controls** tab by hand: it must stay as you set it.
8. Press **Freeze/Run** (stop scanning). Disabled controls (for example Play/Stop in Cine, if disabled) must show grey text that you can read.
9. **B Controls**: check that "Frames Num.:" and "Compound Subframe:" are shown in full.
10. Look at the tabs (dark, with a blue-grey bar under the selected tab, dark scroll arrows), group frames (Scan Mode, Cine, TGC — dark, with a thin frame) and check boxes / radios (dark squares and circles with a blue-grey mark).
11. Close the program, start it again: the log from step 3–10 must be in `logs\`.
12. If all is fine — say so, and I push to GitHub (this task's commit is local only).

## Git

Local commit "TASK_artus_studio_rfwin_ui3.md: …" — no push (see the commit hash in the chat message).
