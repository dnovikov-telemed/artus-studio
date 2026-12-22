@echo off
rem 22.12e (TASK_artus_studio_pc_hilbert.md): AciCompound::Add (Intake + Output) = 7358925 bit for bit (rules mean / pyramid_db / sdk_pyramid / motion comp)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_e_bitexact
if not exist objold mkdir objold
if not exist objnew mkdir objnew
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\tools\compound_load\old" e_bitexact.cpp "C:\rx\rfdc_src\tools\compound_load\old\AciCompound.cpp" /Fe:e_old.exe /Fo:objold\ > build_old.txt 2>&1
echo build_old=%errorlevel%
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" e_bitexact.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:e_new.exe /Fo:objnew\ > build_new.txt 2>&1
echo build_new=%errorlevel%
if not exist C:\rx\results\pc_hilbert mkdir C:\rx\results\pc_hilbert
C:\rx\rfdc_src\tools\compound_e_bitexact\e_old.exe C:\rx\results\pc_hilbert\bitexact_old_7358925.txt
C:\rx\rfdc_src\tools\compound_e_bitexact\e_new.exe C:\rx\results\pc_hilbert\bitexact_new.txt
fc /b C:\rx\results\pc_hilbert\bitexact_old_7358925.txt C:\rx\results\pc_hilbert\bitexact_new.txt > C:\rx\results\pc_hilbert\bitexact_fc.txt
echo fc=%errorlevel%
