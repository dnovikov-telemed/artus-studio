@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\rx\rfdc_src\tools\compound_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" compound_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_test.exe /Fo:.\ > build_compound_test.txt 2>&1
echo build=%errorlevel%
rem 21.12c (TASK_artus_studio_build_20261221.md): run after the build; report in results\build_20261221\compound_test
if not exist compound_test.exe exit /b 1
if not exist C:\rx\results\build_20261221\compound_test mkdir C:\rx\results\build_20261221\compound_test
C:\rx\rfdc_src\tools\compound_test\compound_test.exe C:\rx\results\build_20261221\compound_test > compound_test_out.txt 2>&1
echo run=%errorlevel%
