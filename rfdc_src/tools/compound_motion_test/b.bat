@echo off
rem 21.12 (TASK_artus_studio_compound_motion_gate.md): motion gate of the ACI compound - C++ vs compound_motion.py, gate off, time
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\rx\rfdc_src\tools\compound_motion_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" compound_motion_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_motion_test.exe /Fo:.\ > build_compound_motion_test.txt 2>&1
echo build=%errorlevel%
if not exist compound_motion_test.exe exit /b 1
if not exist C:\rx\results\compound_motion mkdir C:\rx\results\compound_motion
C:\rx\rfdc_src\tools\compound_motion_test\compound_motion_test.exe C:\rx\results\compound_motion > compound_motion_test_out.txt 2>&1
echo run=%errorlevel%
