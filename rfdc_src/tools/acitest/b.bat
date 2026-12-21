@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\acitest
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" acitest.cpp "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:acitest.exe /Fo:.\ > build_acitest.txt 2>&1
echo build=%errorlevel%
rem 21.12c (TASK_artus_studio_build_20261221.md): run after the build (old ACI vectors); output in results\build_20261221\acitest
if not exist acitest.exe exit /b 1
if not exist C:\rx\results\build_20261221\acitest mkdir C:\rx\results\build_20261221\acitest
C:\rx\rfdc_src\tools\acitest\acitest.exe C:\rx\aci_chain C:\rx\recordings\ELEV1\ArtUs_20261210\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin "" C:\rx\results\build_20261221\acitest > C:\rx\results\build_20261221\acitest\acitest_out.txt 2>&1
echo run=%errorlevel%
