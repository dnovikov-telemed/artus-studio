@echo off
rem 22.12e (TASK_artus_studio_pc_hilbert.md, section 4): presets of the Compound tab set the whole set; report results\pc_hilbert\presets_check.txt
rem Flags as sample.vcxproj Release x64 (MFC Dynamic, Unicode, no /utf-8), as tools\compound_page_layout.
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_presets_e
cl /nologo /O2 /MD /EHsc /W3 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" presets_e.cpp "C:\rx\rfdc_src\sample\ScCompPage.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:presets_e.exe /Fo:.\ /link /SUBSYSTEM:CONSOLE > build_presets_e.txt 2>&1
echo build=%errorlevel%
if not exist presets_e.exe exit /b 1
if not exist C:\rx\results\pc_hilbert mkdir C:\rx\results\pc_hilbert
C:\rx\rfdc_src\tools\compound_presets_e\presets_e.exe C:\rx\results\pc_hilbert > presets_e_out.txt 2>&1
echo run=%errorlevel%
