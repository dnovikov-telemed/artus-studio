@echo off
rem 22.12e (TASK_artus_studio_pc_hilbert.md, section 5): the same compound load test on the OLD code (7358925: ScDisplay / AciCompound copies
rem in tools\compound_load\old + the same test delay); report results\pc_hilbert\load\compound_load_old.txt
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\compound_load_old
if not exist C:\rx\results\pc_hilbert\load mkdir C:\rx\results\pc_hilbert\load
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /DOLD_CODE /I"C:\rx\rfdc_src\tools\compound_load\old" /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" "C:\rx\rfdc_src\tools\compound_load\compound_load.cpp" "C:\rx\rfdc_src\tools\compound_load\old\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\tools\compound_load\old\AciCompound.cpp" /Fe:compound_load_old.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_compound_load_old.txt 2>&1
echo build=%errorlevel%
if not exist compound_load_old.exe exit /b 1
C:\rx\rfdc_src\tools\compound_load_old\compound_load_old.exe C:\rx\results\pc_hilbert\load 60 > compound_load_old_out.txt 2>&1
echo run=%errorlevel%
