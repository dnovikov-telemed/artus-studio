# TASK: put the ArtUs Studio code under git (private repo on Dmitry's personal GitHub)

Decision: Dmitry, 15.12.2026.

When to run:
- After TASK_artus_studio_fa_lcc2_ui is built and checked.
- Before TASK_artus_studio_aci_rename, so that the rename becomes one clean, reviewable commit.

## Preconditions

- Dmitry creates an EMPTY private repository on his personal GitHub, e.g. artus-studio: no README, no license.
- He gives the URL in the Claude Code chat.
- Check that git is installed: `git --version`. If it is missing, stop and tell Dmitry. Do not install anything without his consent.
- Authentication goes through Git Credential Manager or `gh auth login`, done by Dmitry in the browser. Never ask for or type a password or token.

## Repository root: C:\rx, with a whitelist .gitignore

Ignore everything by default, then include only:

- rfdc_src\, excluding x64\, Debug\, Release\, .vs\, *.user, *.aps, *.ipch, *.pdb, *.obj, *.exe, *.dll, *.lib, *.ilk
- edan_chain\ — Python reference, test vectors (*.json, *.u8), calib_*\ CSV profiles; excluding __pycache__\
- calib\ — CSV only
- tools\ — scripts only
- recordings\**\code\*.py and recordings\**\*.md — analysis scripts and notes, not data
- CLAUDE.md, BUGS_artus_studio.md, WISHLIST_artus_studio.md, TASK_*.md
- results\*.md

## Never commit

- recordings data (.bin, .frm, .bmp, .avi, .mp4, .cin, .raw, .png)
- reference\, registry_backup\
- echowave_src\, echowave_II_src\, usgfw2_src\, sdk\, rf_data_control_2.3.0\, rfdc_src_old\, rfdc_build_prev\, rfdc_mod\, dshow\, plans\
- *.bak_* files
- any file larger than 5 MB

## Steps

1. Write .gitignore and run `git init`.
2. Run `git status`. Show Dmitry the list of files to be committed with the total size, and wait for his "да".
3. Make the first commit: "Initial import: ArtUs Studio state after FA/LCC2 (15.12.2026)".
4. Add the remote and push to the main branch.
5. Add a section to C:\rx\CLAUDE.md stating that every future TASK ends with:
   - a commit whose message names the TASK file;
   - a push after Dmitry confirms the device check.
6. Write the report to C:\rx\results\git_repo_setup.md: file count, size, remote URL, the .gitignore text.

## Constraints

- Work only in C:\rx.
- Do not delete or move any existing file. Git must not rewrite files, so use no checkout/reset over the working tree.
- Do not change line endings: set `core.autocrlf false`.
