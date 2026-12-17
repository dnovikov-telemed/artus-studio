# TASK: rename "Edan" chain to ACI (ArtUs Calibrated Imaging)

Decision: Dmitry, 15.12.2026. Updated 17.12.2026 (items 6-8, constraints) after the device checks of 16-17.12.
Close ArtUs Studio before running. The device is not needed for this task.

## Goal

The processing chain called "Edan-like" or "Edan chain" is renamed "ArtUs Calibrated Imaging", short form "ACI". The competitor device is referred to as "reference-class system" or "reference". The model name must not appear in the UI, the code identifiers, or the ini/json keys.

## Scope

1. UI.
   - The tab "Edan" becomes "ACI".
   - The tint checkbox "Edan tint" becomes "Cool tint". The ratio stays 0.87 : 0.91 : 1.
   - The comparison mode showing the reference raster ("Edan raster") becomes "Reference raster".
   - Check every other label, tooltip, status-bar text, title text and message box (including the "EDAN ON: ..." part of the window title and the "[EDAN]" log tag -> "[ACI]").
2. Code: rename classes, functions, variables, file names and comments (edan* -> aci*) in rfdc_src.
3. Config.
   - Rename ini sections and keys to aci* ([edan] -> [aci], [edan_fa] -> [aci_fa], keys such as edan_raster -> reference_raster).
   - Backward compatibility: if an old key or section is present and the new one is absent, read the old one and write it back under the new name on the next save. Log this once.
4. Folder C:\rx\edan_chain.
   - Copy it to C:\rx\aci_chain and update every reference: ini (calib_dir/target paths), test_vectors*.json, edantest/edanlive.
   - Rename the tools to acitest/acilive.
   - The target profile target_edan_L12-5HQ_F8-11.csv gets a neutral name in aci_chain (for example target_reference_F8-11.csv); the old name is still accepted when read from an old ini.
   - Do not delete the old folder. Put a README_moved.txt in it pointing to the new location.
5. header.json: rename the block to "aci" (and "edan_fa" to "aci_fa"). The reader must accept the old names in existing recordings.
6. Old comments with the word «наш» in sampleDlg.cpp (from 25.11) and anywhere else in rfdc_src: reword them without that word. The word must not remain anywhere in C:\rx\rfdc_src, the ini files or C:\rx\aci_chain (check with a search and list the result in the report).
7. header.json, block "device", apodization. Today it puts the base registry key "L15-7H40-A5" (apodL15L18.bin, standard) in the field "apodization" and the key "L15-7H40-A5,ver.2" (apod125l40hi_U_F1p2 - Copy.bin) in "apodization_other_keys". On 16.12 this was read as "the device uses the standard apodization", which is wrong: the device uses ver.2 (U_F1p2, Dmitry checked the registry 17.12).
   - The program cannot tell which key the driver uses. So: write all keys found for the probe in one list "apodization_keys" (key, file, path, sha256), none marked as active.
   - New ini key [aci] apodization_in_use (text, default empty). Dmitry sets it by hand (now: "L15-7H40-A5,ver.2"). header.json writes it as "apodization_in_use" with the note "set by hand in ini"; empty -> "unknown".
   - The ACI tab status line shows the value, or "apodization in use: unknown (set [aci] apodization_in_use)".
8. Remove the temporary key [test] no_device from the code only if it is not needed for the checks below; if kept, document it in the report and in a comment (it must not be in sc_interp.ini after the task).

## Out of scope - do not rename

- Recording folders and file names under C:\rx\recordings (historical data, e.g. Edan_20261216).
- Analysis scripts in the recordings folders.
- Project report documents in C:\rx\results.
- Anything outside C:\rx.

## Verification

- All test vectors pass as before (acitest, acilive, fa_rate, fa_offline): bit-exact, or <= 1 level where it was <= 1 level before. Compare with C:\rx\results\rfwin_ui3\.
- An old ini (backup copy of today's sc_interp.ini) loads without loss of settings; after one save it holds the new names.
- An old recording with an "edan" header block opens (e.g. C:\rx\recordings\PH2\ArtUs_20261216\*.header.json).
- grep -i edan over rfdc_src and aci_chain finds only the compatibility code and the comments that explain it.
- Search for «наш» over rfdc_src, aci_chain and the ini files: 0 hits.
- Write the report to C:\rx\results\artus_studio_aci_rename.md. It must list the renamed items, the compatibility rules, the «наш» search result and the new apodization fields, plus device steps for Dmitry at the end.

## Constraints

- Rules of C:\rx\CLAUDE.md. Work only in C:\rx.
- Back up every file before changing it (*.bak_20261217); do not overwrite existing .bak files.
- Before building, copy ArtUsStudio.exe to ArtUsStudio.exe.bak_20261217.
- Launch ArtUsStudio.exe only with the temporary ini key [test] no_device=1 (as in TASK_artus_studio_rfwin_ui3), and remove the key afterwards.
- Keep line endings as they are (CRLF files stay CRLF); no sed -i.
- Do not use the word «наш» anywhere.
- UI rule: visible message plus sound for every action and error.
- Git: one commit naming this TASK file; no push until Dmitry confirms the device check.
