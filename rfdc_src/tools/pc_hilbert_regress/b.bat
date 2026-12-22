@echo off
rem 22.12e (TASK_artus_studio_pc_hilbert.md): regression after the compound intake / output split - compound_test (offline vectors,
rem bit for bit) and compound_live (live path ScOwnDisplay -> FA thread -> output) built from the current sources; reports in results\pc_hilbert\regress
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\pc_hilbert_regress
if not exist C:\rx\results\pc_hilbert\regress\compound_test mkdir C:\rx\results\pc_hilbert\regress\compound_test
if not exist C:\rx\results\pc_hilbert\regress\compound_live mkdir C:\rx\results\pc_hilbert\regress\compound_live
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" "C:\rx\rfdc_src\tools\compound_test\compound_test.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_test.exe /Fo:.\ > build_compound_test.txt 2>&1
echo build_compound_test=%errorlevel%
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" "C:\rx\rfdc_src\tools\compound_live\compound_live.cpp" "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_live.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_compound_live.txt 2>&1
echo build_compound_live=%errorlevel%
if exist compound_test.exe C:\rx\rfdc_src\tools\pc_hilbert_regress\compound_test.exe C:\rx\results\pc_hilbert\regress\compound_test > compound_test_out.txt 2>&1
echo run_compound_test=%errorlevel%
if exist compound_live.exe C:\rx\rfdc_src\tools\pc_hilbert_regress\compound_live.exe C:\rx\results\pc_hilbert\regress\compound_live > compound_live_out.txt 2>&1
echo run_compound_live=%errorlevel%
