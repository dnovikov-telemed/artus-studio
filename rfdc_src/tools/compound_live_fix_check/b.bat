@echo off
rem 21.12 (TASK_artus_studio_compound_live_fix.md): compile-only check of the changed ArtUs Studio sources (no link, the program is not touched).
rem Flags as sample.vcxproj Release x64: MFC Dynamic (_AFXDLL), Unicode, no PCH, default C++ standard, no /utf-8.
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_live_fix_check
set SDKI=C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include
cl /nologo /c /O2 /MD /EHsc /W3 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" /I"%SDKI%\USGFWSDK\include" /I"%SDKI%\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" "C:\rx\rfdc_src\sample\sampleDlg.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScDisplay.cpp" /Fo:.\ > build_check.txt 2>&1
echo compile=%errorlevel%
