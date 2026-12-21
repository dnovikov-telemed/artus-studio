@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_live
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" compound_live.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_live.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_compound_live.txt 2>&1
echo build=%errorlevel%
rem 21.12 (TASK_artus_studio_compound_live_fix.md): run after the build (inbox mode: the exe is not started by hand); report in results\compound_live_fix\live
if not exist compound_live.exe exit /b 1
if not exist C:\rx\results\compound_live_fix\live mkdir C:\rx\results\compound_live_fix\live
C:\rx\rfdc_src\tools\compound_live\compound_live.exe C:\rx\results\compound_live_fix\live > compound_live_out.txt 2>&1
echo run=%errorlevel%
