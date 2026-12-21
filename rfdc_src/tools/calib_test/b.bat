@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\calib_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" calib_test.cpp "C:\rx\rfdc_src\sample\ScCalibMath.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:calib_test.exe /Fo:.\ /link user32.lib > build_calib_test.txt 2>&1
echo build=%errorlevel%
rem 21.12c (TASK_artus_studio_build_20261221.md): run after the build; report in results\build_20261221\calib_test
if not exist calib_test.exe exit /b 1
if not exist C:\rx\results\build_20261221\calib_test mkdir C:\rx\results\build_20261221\calib_test
C:\rx\rfdc_src\tools\calib_test\calib_test.exe C:\rx\results\build_20261221\calib_test > calib_test_out.txt 2>&1
echo run=%errorlevel%
