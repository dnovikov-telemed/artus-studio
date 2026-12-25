@echo off
rem 25.12 (TASK_artus_studio_noise.md, item 2): noise_band_test.exe - ScCal::NoiseBandFix (C++) = aci_chain\noise_band.py
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\noise_band_test
if not exist obj mkdir obj
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if exist noise_band_test.exe del noise_band_test.exe
cl %CLF% /arch:AVX2 /c "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:obj\ > build_avx2.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" noise_band_test.cpp "C:\rx\rfdc_src\sample\ScCalibMath.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" obj\AciSimdAvx2.obj /Fe:noise_band_test.exe /Fo:obj\ /link user32.lib > build.txt 2>&1
if not exist noise_band_test.exe echo build FAILED
if not exist noise_band_test.exe exit /b 1
echo build=ok
C:\rx\rfdc_src\tools\noise_band_test\noise_band_test.exe > noise_band_test_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
