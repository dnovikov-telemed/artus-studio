@echo off
rem 22.12 (TASK_artus_studio_pc_hilbert.md): PC Hilbert of point 3 - build, run; report in results\pc_hilbert
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\pc_hilbert_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" pc_hilbert_test.cpp "C:\rx\rfdc_src\sample\AciHilbert.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:pc_hilbert_test.exe /Fo:.\ > build_pc_hilbert_test.txt 2>&1
echo build=%errorlevel%
if not exist pc_hilbert_test.exe exit /b 1
if not exist C:\rx\results\pc_hilbert mkdir C:\rx\results\pc_hilbert
C:\rx\rfdc_src\tools\pc_hilbert_test\pc_hilbert_test.exe C:\rx\results\pc_hilbert > pc_hilbert_test_out.txt 2>&1
echo run=%errorlevel%
