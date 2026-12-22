@echo off
rem 22.12e (TASK_artus_studio_pc_hilbert.md, section 5): compound load test, CURRENT sources; report results\pc_hilbert\load\compound_load.txt
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_load
if not exist C:\rx\results\pc_hilbert\load mkdir C:\rx\results\pc_hilbert\load
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" compound_load.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_load.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_compound_load.txt 2>&1
echo build=%errorlevel%
if not exist compound_load.exe exit /b 1
C:\rx\rfdc_src\tools\compound_load\compound_load.exe C:\rx\results\pc_hilbert\load 60 > compound_load_out.txt 2>&1
echo run=%errorlevel%
