@echo off
rem 22.12f (TASK_artus_studio_speed.md, section 4) / 24.12 (TASK_artus_studio_tracking_latency.md, 3.3 and 5): real-time test of the
rem compound presets in the live path with the input to screen latency; cases from cases.txt; report <outdir>\speed_rt.txt
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed_rt
if exist speed_rt.exe del speed_rt.exe
rem 24.12 (TASK_artus_studio_speed2.md): AVX2 kernels - own file with /arch:AVX2, without /GL
cl/nologo /c /O2 /MD /EHsc /std:c++17 /fp:precise /arch:AVX2 /DNDEBUG /DUNICODE /D_UNICODE "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:AciSimdAvx2.obj > build_speed_rt_avx2.txt 2>&1
echo avx2=%errorlevel%
cl/nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" speed_rt.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" "C:\rx\rfdc_src\sample\ScD3D.cpp" AciSimdAvx2.obj /Fe:speed_rt.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_speed_rt.txt 2>&1
echo build=%errorlevel%
if not exist speed_rt.exe exit /b 1
set MODE=run
if exist mode.txt set /p MODE=<mode.txt
if "%MODE%"=="build" exit /b 0
set OUTD=C:\rx\results\tracking_latency
if exist outdir.txt set /p OUTD=<outdir.txt
if not exist "%OUTD%" mkdir "%OUTD%"
C:\rx\rfdc_src\tools\speed_rt\speed_rt.exe "%OUTD%" C:\rx\rfdc_src\tools\speed_rt\cases.txt > speed_rt_out.txt 2>&1
echo run=%errorlevel%
