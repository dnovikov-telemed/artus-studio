@echo off
rem 25.12 (TASK_artus_studio_noise.md): noise_test.exe from noise_test.cpp + rfdc_src\sample; first word of run.txt: build | run
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\noise
set MODE=build
if exist run.txt for /f "tokens=1" %%a in (run.txt) do set MODE=%%a
echo mode=%MODE%
if not exist obj mkdir obj
if not exist C:\rx\results\noise mkdir C:\rx\results\noise
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if exist noise_test.exe del noise_test.exe
cl %CLF% /arch:AVX2 /c "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:obj\ > build_avx2.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" noise_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" obj\AciSimdAvx2.obj /Fe:noise_test.exe /Fo:obj\ > build.txt 2>&1
if not exist noise_test.exe echo build FAILED
if not exist noise_test.exe exit /b 1
echo build=ok
if "%MODE%"=="build" exit /b 0
C:\rx\rfdc_src\tools\noise\noise_test.exe C:\rx\results\noise > noise_test_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
