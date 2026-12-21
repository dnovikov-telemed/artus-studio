@echo off
rem 22.12b (TASK_artus_studio_compound_rules.md, check 1): rule mean + gate target newest + gate max 1 = gate_fill commit 35b63ed bitwise
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\rx\rfdc_src\tools\compound_rules_bitexact
if not exist objold mkdir objold
if not exist objnew mkdir objnew
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\tools\compound_rules_bitexact\old" bitexact_dump.cpp "C:\rx\rfdc_src\tools\compound_rules_bitexact\old\AciCompound.cpp" /Fe:dump_old.exe /Fo:objold\ > build_old.txt 2>&1
echo build_old=%errorlevel%
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" bitexact_dump.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:dump_new.exe /Fo:objnew\ > build_new.txt 2>&1
echo build_new=%errorlevel%
if not exist C:\rx\results\compound_rules mkdir C:\rx\results\compound_rules
C:\rx\rfdc_src\tools\compound_rules_bitexact\dump_old.exe C:\rx\results\compound_rules\bitexact_old_35b63ed.txt
C:\rx\rfdc_src\tools\compound_rules_bitexact\dump_new.exe C:\rx\results\compound_rules\bitexact_new.txt
fc /b C:\rx\results\compound_rules\bitexact_old_35b63ed.txt C:\rx\results\compound_rules\bitexact_new.txt > C:\rx\results\compound_rules\bitexact_fc.txt
echo fc=%errorlevel%
