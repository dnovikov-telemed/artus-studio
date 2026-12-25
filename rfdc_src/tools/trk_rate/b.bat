@echo off
rem 25.12 (TASK_artus_studio_noise.md, item 5): trk_rate.exe - Intake stages of Tracking at 384 / 96 / 64 beams, every set / every second set
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\trk_rate
if not exist obj mkdir obj
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if exist trk_rate.exe del trk_rate.exe
cl %CLF% /arch:AVX2 /c "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:obj\ > build_avx2.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" trk_rate.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" obj\AciSimdAvx2.obj /Fe:trk_rate.exe /Fo:obj\ > build.txt 2>&1
if not exist trk_rate.exe echo build FAILED
if not exist trk_rate.exe exit /b 1
echo build=ok
C:\rx\rfdc_src\tools\trk_rate\trk_rate.exe > trk_rate_console.txt 2>&1
echo run=%errorlevel%
exit /b 0
