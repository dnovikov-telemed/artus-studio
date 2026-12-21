@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\noise_floor_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" noise_floor_test.cpp "C:\rx\rfdc_src\sample\ScCalibMath.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:noise_floor_test.exe /Fo:.\ /link user32.lib > build_noise_floor_test.txt 2>&1
echo build=%errorlevel%
if not exist noise_floor_test.exe exit /b 1
C:\rx\rfdc_src\tools\noise_floor_test\noise_floor_test.exe > noise_floor_test_out.txt 2>&1
echo run=%errorlevel%
