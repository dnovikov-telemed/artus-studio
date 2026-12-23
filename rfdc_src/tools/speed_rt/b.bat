@echo off
rem 22.12f (TASK_artus_studio_speed.md, section 4): real-time test of the compound presets in the live path; report results\speed\speed_rt.txt
rem seconds per case from secs.txt (default 120)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed_rt
if not exist C:\rx\results\speed mkdir C:\rx\results\speed
set SECS=120
if exist secs.txt set /p SECS=<secs.txt
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" speed_rt.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:speed_rt.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_speed_rt.txt 2>&1
echo build=%errorlevel%
if not exist speed_rt.exe exit /b 1
set ONLY=
if exist only.txt set /p ONLY=<only.txt
set OUTD=C:\rx\results\speed
if exist outdir.txt set /p OUTD=<outdir.txt
if not exist "%OUTD%" mkdir "%OUTD%"
C:\rx\rfdc_src\tools\speed_rt\speed_rt.exe "%OUTD%" %SECS% "%ONLY%" > speed_rt_out.txt 2>&1
echo run=%errorlevel%
