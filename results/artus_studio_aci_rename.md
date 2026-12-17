# ArtUs Studio — TASK_artus_studio_aci_rename.md, report (17.12.2026)

The "Edan" display chain is now **ArtUs Calibrated Imaging (ACI)**. The competitor device is called "reference" / "reference-class system".
Build: `C:\rx\rfdc_src\build_aci.bat` (renamed from build_edan.bat) → msbuild=0, ArtUsStudio.exe build 17.12 18:16.
Backup before the first build: `x64\Release\ArtUsStudio.exe.bak_20261217`. Every changed file has a `*.bak_20261217` copy next to it. A renamed file keeps its copy under the old name (e.g. `sample\EdanChain.cpp.bak_20261217`, `sample\ScEdanPage.h.bak_20261217`).
Line endings were kept: CRLF files stay CRLF (sampleDlg.cpp 14610/14610 lines, sampleDlg.h 1069/1069, new ScAciCompat.h 124/124); mixed files (sc_interp.ini) keep their mix. No `sed -i`.
The device was not used. Registry, TX, power, frequency, pulser and apodization files were not touched; the registry was only read, as before.

## 1. What was renamed

### UI
| before | after |
|---|---|
| tab "Edan" | "ACI" |
| header "Chain "as Edan" from Hilbert I+Q …" | "ArtUs Calibrated Imaging (ACI) from Hilbert I+Q, shown in ScInterp output (F4)" |
| "Edan chain on (F2)" | "ACI chain on (F2)" |
| "Edan raster (0.151 x 0.0641 mm)" | "Reference raster (0.151 x 0.0641 mm)" |
| "Edan tint" | "Cool tint" (ratio 0.87 : 0.91 : 1 unchanged) |
| "TGC pou (as Edan)" | "TGC pou (as reference)" |
| title "… \| EDAN ON: P_cal …" | "… \| ACI ON: P_cal …" |
| messages "Edan: …", "Edan chain ON / off …", "F9: [edan] reloaded - Edan chain …" | "ACI: …", "ACI chain ON / off …", "F9: [aci] reloaded - ACI chain …" |
| status "Edan chain: ON / off (F2)", "Edan frames …" | "ACI chain: …", "ACI frames …" |
| log tag `[EDAN]` | `[ACI]` |

Snapshots: `results\aci_rename\ui\dark1_*.png` and `dark1_disabled_*.png` (test mode, no device).

### Code (rfdc_src)
| before | after |
|---|---|
| sample\EdanChain.h/.cpp, ScEdanPage.h/.cpp | sample\AciChain.h/.cpp, ScAciPage.h/.cpp (`git mv`, history kept) |
| tools\fa_order\ref\EdanChain.h/.cpp | tools\fa_order\ref\AciChain.h/.cpp |
| tools\edantest (edantest.cpp) | tools\acitest (acitest.cpp) |
| tools\edanlive (edanlive.cpp, edanpage.cpp) | tools\acilive (acilive.cpp, acipage.cpp) |
| build_edan.bat (build_edan.log) | build_aci.bat (build_aci.log) |
| classes / structs EdanChain, CScEdanPage, EdanParams, EdanFaParams, EdanConsts, EdanProfile, EdanStatus, EdanIqGeom, EdanInput, EdanFa, EdanShot, EdanAcq | AciChain, CScAciPage, AciParams, AciFaParams, AciConsts, AciProfile, AciStatus, AciIqGeom, AciInput, AciFa, AciShot, AciAcq |
| functions ScEdan* (ScEdanApply, ScEdanSetOn, ScEdanLoadIni, ScEdanJson, …), SetEdan*, GetEdan*, BuildEdanMap, EdanFaMode* | ScAci*, SetAci*, GetAci*, BuildAciMap, AciFaMode* |
| members m_edan*, m_edanSt, m_edanOn, … | m_aci*, m_aciSt, m_aciOn, … |
| constants EDAN_TGC_MAX, EDAN_FA_*, WM_MESSAGE_SC_EDAN(_CALIB) | ACI_TGC_MAX, ACI_FA_*, WM_MESSAGE_SC_ACI(_CALIB) |

- The rename was done by one script with fixed rules: about 1200 occurrences in 50 files (sample, tools, both ini files). Words that meant the device became "reference" (raster, "as Edan", "like the Edan screen", "FA steps of Edan"). References to the task file `TASK_artus_studio_edan_chain.md` became "ACI chain task of 11.12".
- Old build outputs and the old snapshots of the tools (edantest.exe, edanlive.exe, *.obj, build_*.txt, edanpage*.png/bmp, edanlive_screen.*) were moved to `tools\acitest\old_before_aci_rename\` and `tools\acilive\old_before_aci_rename\`. Nothing was deleted.

### Config
| before | after |
|---|---|
| `[edan]` | `[aci]` |
| `[edan_fa]` | `[aci_fa]` |
| `[edan] edan_raster` | `[aci] reference_raster` |
| `target=C:\rx\edan_chain\target_edan_L12-5HQ_F8-11.csv` | `target=C:\rx\aci_chain\target_reference_F8-11.csv` |
| header.json blocks `"edan"`, `"edan_fa"`, key `"edan_raster"` | `"aci"`, `"aci_fa"`, `"reference_raster"` |
| test_vectors*.json key `"edan_raster"`, field `"target"` | `"reference_raster"`, `target_reference_F8-11.csv` |

### Folder C:\rx\edan_chain → C:\rx\aci_chain
- Copied without `__pycache__`.
- In the copy: edan_chain.py → aci_chain.py, test_edan_chain.py → test_aci_chain.py, target_edan_L12-5HQ_F8-11.csv → **target_reference_F8-11.csv**, edan_chain_check.png → aci_chain_check.png.
- The target data lines are byte-identical; only the header comment changed: "Edan AX8 L12-5HQ" → "reference-class system, linear probe".
- In the Python files "Edan" (the device) → "reference" and EDAN_*_PITCH_MM → REF_*_PITCH_MM; json files were updated the same way. `import aci_chain, lcc` works.
- The old folder is unchanged except for the new `C:\rx\edan_chain\README_moved.txt`, which points to the new location.
- .gitignore: the same whitelist added for aci_chain, plus edan_chain\README_moved.txt (backup .gitignore.bak_20261217).

## 2. Compatibility rules (old names are still read)

| what | rule | where |
|---|---|---|
| ini sections `[edan]`, `[edan_fa]` | if the new section is absent: the section header is renamed to `[aci]` / `[aci_fa]` in sc_interp.ini at start (and at F9), all keys and comments kept byte for byte. If both exist: the new one wins, the old one is left and the log says "[edan] ignored". | sample\ScAciCompat.h, sampleDlg.cpp (before the first ini read; F9 after the pending writes) |
| ini key `edan_raster` in `[aci]` | renamed to `reference_raster` if that key is absent | same |
| safety | before changing the ini, the program copies it to `sc_interp.ini.before_aci_<YYYYMMDD_HHMMSS>`; if the copy fails, the ini is not changed and an ERROR message is shown | same |
| visible reaction | log line once `[INI] names before 17.12 (ACI rename): …` plus a title message "ini: old names renamed: [edan] -> [aci]; …" with a beep | sampleDlg.cpp (ACI tick) |
| old target name | `target_edan_L12-5HQ_F8-11.csv` is used as given if it exists (old folder kept); if it is missing: `target_reference_F8-11.csv` in the same folder, then in C:\rx\aci_chain (log `[ACI] … old name, … used`) | ScAciCompat::Target |
| header.json of old recordings | the new reader `rfdc_src\tools\aci_header\aci_header.py` (`load()` / CLI) maps `edan`→`aci`, `edan_fa`→`aci_fa`, `edan_raster`→`reference_raster`, `apodization`+`apodization_other_keys`→`apodization_keys`, missing `apodization_in_use`→"unknown"; lists the mappings in `_compat`; the file is not changed | tools\aci_header |
| old test vectors | acitest reads `reference_raster`, or `edan_raster` if only the old key is present | tools\acitest\acitest.cpp:70 |

Before 17.12 there was no program that read header.json (C++ and Python were searched). The reader is new.

The ini change happens at start, not at the first save. Result: after one start the file holds the new names, and the old file is kept as a copy.

## 3. Search results

- `grep -i edan` over rfdc_src and aci_chain (text files; without `*.bak_*`, logs, the old hang reports `x64\Release\hang_20261215-*.txt`, `old_before_aci_rename\`, build logs and .tlog) — **27 lines, all compatibility code or comments explaining it** (`results\aci_rename\grep_edan.txt`):
  - `sample\ScAciCompat.h` 9;
  - `tools\aci_header\aci_header.py` 5;
  - `tools\aci_ini_compat\aci_ini_compat.py` 6;
  - `sampleDlg.cpp` 2 and `sampleDlg.h` 1 (comments at the compatibility calls);
  - `acitest.cpp` 1 (old vector key);
  - `x64\Release\sc_interp.ini` 1 (comment on the old names);
  - aci_chain 2: the path of the historical recording `recordings\GDR1\Edan_20261210` (recordings are not renamed — out of scope), with a comment.
- **«наш»** over rfdc_src, aci_chain and all ini files (8 .ini in rfdc_src, without backups): **0 hits** (`results\aci_rename\grep_nash.txt` is empty).
  - Before the change: 42 hits in sampleDlg.cpp (14), ScInterp.h (9), ScInterp.cpp (4), sampleDlg.h (3), ScDisplay.h (2), ScCompareWnd.h (2), ScPlan.cpp, owntest.cpp, rfdc_src\sc_interp.ini and 5 plantest json files.
  - They were reworded: «наш вывод» → «вывод ScInterp», «наша билинейная» → «билинейная ScInterp», «наше ядро» → «своё ядро (ядро F7)», «если не нашли» → «если не найдено», «против нашего» → «против ScInterp», etc.
  - The `*.bak_*` copies (91 files) still contain the word; they are copies and were not changed.
- "L12-5HQ" / "AX8": only in the compatibility file name in ScAciCompat.h (2 lines).

## 4. Apodization (item 7)

header.json, block "device":

| field | content |
|---|---|
| `apodization_keys` | **all** registry keys found for the probe, in one list: the base key `<probe>` and every `<probe>,…` (e.g. `L15-7H40-A5`, `L15-7H40-A5,ver.2`), each with `registry_key`, `file`, `path`, `sha256`. None is marked as active. |
| `apodization_keys_note` | "all registry keys found for this probe …; none is marked as active: the SDK does not report which one the driver uses" |
| `apodization_in_use` | the value of ini `[aci] apodization_in_use`; empty → `"unknown"` |
| `apodization_in_use_note` | "set by hand in ini [aci] apodization_in_use" (+ " (empty)") |

- The old fields `apodization` (base key) and `apodization_other_keys` are no longer written; the reader maps them for old recordings.
- PH2 16.12, 3 files: `apodization_keys: L15-7H40-A5 (apodL15L18.bin), L15-7H40-A5,ver.2 (apod125l40hi_U_F1p2 - Copy.bin)`, `apodization_in_use: unknown` (`results\aci_rename\header_old_read.txt`).
- The ini now has `[aci] apodization_in_use=L15-7H40-A5,ver.2`, with a comment that says it is set by hand (your registry check on 17.12). The program writes the key empty into an ini that does not have it.
- The ACI tab status shows "apodization in use: L15-7H40-A5,ver.2 (set by hand in ini [aci])", or "apodization in use: unknown (set [aci] apodization_in_use)" when the key is empty.

The header.json fields could not be checked on a real recording (that needs the device); the code was reviewed and the reader was checked on the PH2 files.

## 5. Test key [test] no_device (item 8)

Kept in the code: the checks below need it (snapshots, old-ini start).
- The comment at the key (sampleDlg.cpp, CreateUsgControls) says why, and that it must not stay in sc_interp.ini.
- It was added to the ini only for the test starts and removed after each one. The ini is byte-equal to the state before the snapshots, and `[test]` is not in sc_interp.ini.

## 6. Checks

| check | result | file (results\aci_rename\) |
|---|---|---|
| acitest (test vectors + 11 vectors, LCC, extra) | ALL CHECKS PASSED (0 errors). Every vector line is the same as in rfwin_ui3: the same bit-exact / ≤ 1 level results. Only the names, the target name and the timing tables differ. | acitest.txt |
| acilive, 7 runs (FA trad1/2/3/adaptive/off, after_gray, LCC off, Freeze) | 7 × "ALL CHECKS PASSED", 56 OK lines as in rfwin_ui3; after removing names and timing, 0 lines differ | acilive_runs.txt |
| fa_rate | ALL CHECKS PASSED | fa_rate.txt |
| fa_offline --float (adaptive_64_150, adaptive_384_33) | BITWISE EQUAL (300 and 60 frames) | fa_rate_offline.txt |
| dark_chain (dark_ui 0/1/0) | BITWISE EQUAL | dark_chain.txt |
| old ini (`sc_interp.ini.bak_20261217`, today's ini before the rename) | [edan] 28 keys → [aci]: 0 lost, 0 changed; [edan_fa] 8 keys → [aci_fa]: 0 lost, 0 changed; other 10 sections unchanged; added by the program: `apodization_in_use`; copy before_aci made (= input); log line present; current ini put back → **ALL OK** | ini_compat\aci_ini_compat.txt, ini_compat\sc_interp.ini.after_one_start |
| title message of the migration | shown 5.5 s after start (after the TEST MODE notice), with a beep | ini_compat\title_check.txt |
| old recording header.json (PH2 ArtUs_20261216, 3 files) | read; all old names mapped | header_old_read.txt |
| tool builds | acitest, acilive, fa_rate, dark_chain, fa_order, fa_offline: build=0 | — |

- Every program start was in test mode (Usgfw2 not opened): "acquisition: no", exit code 0, 0 new watchdog reports.
- The first old-ini run stopped on a console encoding error in my script. The program had already renamed the ini; its copy is kept in `ini_compat\run1_crashed_script\`, and the current ini was put back by the script. The second run is the one reported above.
- Already known, not caused by this task: `fa_offline\b.bat` part "test" (fatest.exe) does not link — the same unresolved chain symbols as before (9 errors in the committed build_test.txt, now 11). `acilive\b.bat` part "gl" (acitest_gl) also failed before (build_gl=2 on 16.12). The tools used for the checks build.

## 7. Notes and questions for Dmitry

1. The ini is renamed at program start, not at the first save. The task says "on the next save"; the result is the same, and the old file is kept as a copy. Tell me if you want it written only at exit.
2. The comments inside the old `[edan]` section of an old ini stay as they were (only the section and key names change). The current ini was updated fully.
3. `recordings\GDR1\Edan_20261210` stays in two aci_chain scripts as a path: recordings were out of scope.
4. The commit also contains the 6 files from recordings\PH2 (2 README.md, 4 .py) that were staged on 17.12.

## Device steps for Dmitry

1. Connect the probe; put the CIRS 040GSE phantom in place. Start `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`.
2. The title bar must not show any "ini: old names …" message (the ini already uses the new names). The right panel has the tab **ACI** (third tab), not "Edan".
3. Open the **ACI** tab. Check:
   - the header "ArtUs Calibrated Imaging (ACI) …";
   - "ACI chain on (F2)", "Reference raster (…)", "Cool tint", "TGC pou (as reference)";
   - the status line "apodization in use: L15-7H40-A5,ver.2 (set by hand in ini [aci])".
4. Press **F2**. The message and the title must say "ACI chain ON …" and "ACI ON: P_cal …", and you hear a beep. The image is as before (same gain / DR / TGC / LCC / FA as yesterday).
5. Click **Cool tint** off and on: the message "Cool tint off / ON …" and a beep.
6. Press **F9**: the message "F9: [aci] reloaded - ACI chain ON; …".
7. Make one RF recording, as usual. In `<name>.header.json` check:
   - blocks `"aci"`, `"aci_fa"`, `"reference_raster"`;
   - in `"device"`: `"apodization_keys"` with both keys, and `"apodization_in_use": "L15-7H40-A5,ver.2"`.
   You can show it with: `py -I C:\rx\rfdc_src\tools\aci_header\aci_header.py <recording folder>`.
8. Open `sc_interp.log`: the tags are `[ACI]`, not `[EDAN]`.
9. Optional, old-ini check:
   1. Close the program.
   2. Copy `x64\Release\sc_interp.ini.bak_20261217` over `sc_interp.ini`.
   3. Start the program. The title shows "ini: old names renamed: [edan] -> [aci]; …" with a beep, and all settings are as before.
   4. Close the program. If you want, put back the current ini from `results\aci_rename\ini_compat\sc_interp.ini.current_kept_aside`. The `apodization_in_use` line is in that copy; the old ini does not have it.
10. If all is fine — tell me, and I push to GitHub.

## Git

One local commit "TASK_artus_studio_aci_rename.md: …", no push.
