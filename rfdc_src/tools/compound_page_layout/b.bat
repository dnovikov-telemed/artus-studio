@echo off
rem 22.12d (TASK_artus_studio_compound_panel.md 4.5): offline layout check of the Compound tab (CScCompPage); ArtUsStudio.exe is not started.
rem Flags as sample.vcxproj Release x64: MFC Dynamic (_AFXDLL), Unicode, no PCH, default C++ standard, no /utf-8.
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_page_layout
cl /nologo /O2 /MD /EHsc /W3 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" compound_page_layout.cpp "C:\rx\rfdc_src\sample\ScCompPage.cpp" "C:\rx\rfdc_src\sample\ScDarkUi.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_page_layout.exe /Fo:.\ /link /MANIFEST:EMBED /SUBSYSTEM:CONSOLE > build_compound_page_layout.txt 2>&1
echo build=%errorlevel%
if not exist compound_page_layout.exe exit /b 1
if not exist C:\rx\results\compound_panel mkdir C:\rx\results\compound_panel
.\compound_page_layout.exe C:\rx\results\compound_panel >compound_page_layout_out.txt 2>&1
echo run=%errorlevel%
