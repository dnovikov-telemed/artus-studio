# Git repository setup (TASK_git_repo_setup.md), 16.12.2026

## Result

| item | value |
|---|---|
| repository root | C:\rx (git 2.56.1.windows.1, Git Credential Manager 2.9.1) |
| remote | https://github.com/dnovikov-telemed/artus-studio.git (private), branch main |
| first commit | 92776aa "Initial import: ArtUs Studio state after FA/LCC2 (15.12.2026)" |
| files in the first commit | 346 |
| size of these files | 29.63 MB (largest 4.28 MB: rfdc_src/build_release_x64.log) |
| push | `git push -u origin main` ok; remote main = 92776aa0f4b440d37c55b75a0b16f3e77b14be83 (checked with git ls-remote) |
| local settings | core.autocrlf false, core.safecrlf false, core.longpaths true; user.name dnovikov-telemed, user.email dnovikov-telemed@users.noreply.github.com (this repository only) |

Dmitry confirmed the list ("da", 16.12.2026) as shown: all 346 files, including test outputs in rfdc_src (24 files, 14.5 MB: .log, .bmp, .pgm, .png, one .dmp). They can be removed from git later with `git rm --cached` + a .gitignore line; that does not touch the files on disk.

## By folder (first commit)

| folder | files | MB |
|---|---|---|
| rfdc_src (top: build_release_x64.log, manual docx/pdf, sample.sln, readme ...) | 10 | 8.1 |
| rfdc_src/tools | 121 | 13.7 |
| rfdc_src/sample | 85 | 4.8 |
| rfdc_src/_orig_2.3.0 | 3 | 0.3 |
| edan_chain | 32 | 2.3 |
| results/*.md | 22 | 0.25 |
| top of C:\rx (CLAUDE.md, BUGS, WISHLIST, TASK_*.md, .gitignore) | 25 | 0.16 |
| recordings (code/*.py, *.md) | 44 | 0.08 |
| tools | 3 | 0.03 |
| calib | 1 | 0.00 |

Full list: C:\rx\results\tmp_20261215d\git_files_to_commit.txt.

## Notes
- rfdc_src/build_edan.log (6.26 MB) is excluded by name: over the 5 MB limit. git cannot filter by size; the size was checked before the commit.
- Added to the build-output exclusions beyond the task list: *.exp, *.iobj, *.ipdb, *.idb, *.tlog, *.lastbuildstate, *.pch, rfdc_src/**/obj/; also *.pyc.
- Author name and e-mail: the GitHub no-reply address is used so that the work e-mail does not go to GitHub. Change with `git config user.email ...` in C:\rx if wanted.
- No file was deleted or moved; no checkout/reset. Before CLAUDE.md was changed, a copy was saved as CLAUDE.md.bak_20261216 (ignored by git).
- CLAUDE.md got the section "Git (Дмитрий, 15.12.2026)": every TASK ends with a commit naming the TASK file, and a push after Dmitry confirms the device check.

## .gitignore

```
# C:\rx - whitelist .gitignore (TASK_git_repo_setup.md, 16.12.2026)
# Everything is ignored by default; only the entries below are taken.
# Never committed: recordings data, reference\, registry_backup\, echowave_src\, echowave_II_src\, usgfw2_src\, sdk\,
# rf_data_control_2.3.0\, rfdc_src_old\, rfdc_build_prev\, rfdc_mod\, dshow\, plans\, *.bak_* files, files > 5 MB.

/*

# --- top-level documents ---
!/.gitignore
!/CLAUDE.md
!/BUGS_artus_studio.md
!/WISHLIST_artus_studio.md
!/TASK_*.md

# --- rfdc_src: sources, without build output ---
!/rfdc_src/
/rfdc_src/**/x64/
/rfdc_src/**/Debug/
/rfdc_src/**/Release/
/rfdc_src/**/.vs/
/rfdc_src/**/obj/
*.user
*.aps
*.ipch
*.pdb
*.obj
*.exe
*.dll
*.lib
*.ilk
# other compiler / linker output (same kind as the list above)
*.exp
*.iobj
*.ipdb
*.idb
*.tlog
*.lastbuildstate
*.pch

# --- edan_chain: Python reference, test vectors, calib_* CSV profiles ---
!/edan_chain/
/edan_chain/**
!/edan_chain/**/
!/edan_chain/**/*.py
!/edan_chain/**/*.json
!/edan_chain/**/*.u8
!/edan_chain/**/*.csv
!/edan_chain/**/*.md
__pycache__/

# --- calib: CSV only ---
!/calib/
/calib/**
!/calib/**/
!/calib/**/*.csv

# --- tools: scripts only ---
!/tools/
/tools/**
!/tools/**/
!/tools/**/*.py
!/tools/**/*.bat
!/tools/**/*.cmd
!/tools/**/*.ps1
!/tools/**/*.sh

# --- recordings: analysis scripts and notes, not data ---
!/recordings/
/recordings/**
!/recordings/**/
!/recordings/**/code/*.py
!/recordings/**/*.md

# --- results: reports only ---
!/results/
/results/**
!/results/*.md

# --- never, anywhere ---
*.bak_*
*.pyc

# --- files larger than 5 MB (checked 16.12.2026) ---
/rfdc_src/build_edan.log
```
