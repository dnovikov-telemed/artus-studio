@echo off
rem 22.12d (TASK_artus_studio_compound_panel.md): build tools\compound_test only (no run), log in tools\compound_test\build_compound_test.txt
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\rx\rfdc_src\tools\compound_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" compound_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_test.exe /Fo:.\ > build_compound_test.txt 2>&1
echo build=%errorlevel%
