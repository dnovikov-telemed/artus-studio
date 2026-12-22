@echo off
rem 22.12f (TASK_artus_studio_speed.md, section 4): previous tests on the current sources, built here, reports into results\speed\reg\<test>
rem (the reports of the earlier tasks stay as they are). Tests: compound_test, compound_motion_test, compound_live, acitest, noise_floor_test, calib_test
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set T=C:\rx\rfdc_src\tools
set O=C:\rx\results\speed\reg
set W=C:\rx\rfdc_src\tools\speed_reg
set SDKI=/I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses"
for %%d in (compound_test compound_motion_test compound_live acitest noise_floor_test calib_test) do (
  if not exist %O%\%%d mkdir %O%\%%d
  if not exist %W%\%%d mkdir %W%\%%d
)
cd /d %W%\compound_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" %T%\compound_test\compound_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_test.exe /Fo:.\ > build.txt 2>&1
echo compound_test build=%errorlevel%
%W%\compound_test\compound_test.exe %O%\compound_test >%O%\compound_test\out.txt 2>&1
echo compound_test run=%errorlevel%
cd /d %W%\compound_motion_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" %T%\compound_motion_test\compound_motion_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_motion_test.exe /Fo:.\ > build.txt 2>&1
echo compound_motion_test build=%errorlevel%
%W%\compound_motion_test\compound_motion_test.exe %O%\compound_motion_test >%O%\compound_motion_test\out.txt 2>&1
echo compound_motion_test run=%errorlevel%
cd /d %W%\compound_live
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" %SDKI% %T%\compound_live\compound_live.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:compound_live.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build.txt 2>&1
echo compound_live build=%errorlevel%
%W%\compound_live\compound_live.exe %O%\compound_live >%O%\compound_live\out.txt 2>&1
echo compound_live run=%errorlevel%
cd /d %W%\acitest
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" %T%\acitest\acitest.cpp "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:acitest.exe /Fo:.\ > build.txt 2>&1
echo acitest build=%errorlevel%
%W%\acitest\acitest.exe C:\rx\aci_chain C:\rx\recordings\ELEV1\ArtUs_20261210\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin "" %O%\acitest > %O%\acitest\out.txt 2>&1
echo acitest run=%errorlevel%
cd /d %W%\noise_floor_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" %T%\noise_floor_test\noise_floor_test.cpp "C:\rx\rfdc_src\sample\ScCalibMath.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:noise_floor_test.exe /Fo:.\ /link user32.lib > build.txt 2>&1
echo noise_floor_test build=%errorlevel%
%W%\noise_floor_test\noise_floor_test.exe >%O%\noise_floor_test\out.txt 2>&1
echo noise_floor_test run=%errorlevel%
cd /d %W%\calib_test
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" %T%\calib_test\calib_test.cpp "C:\rx\rfdc_src\sample\ScCalibMath.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:calib_test.exe /Fo:.\ /link user32.lib > build.txt 2>&1
echo calib_test build=%errorlevel%
%W%\calib_test\calib_test.exe %O%\calib_test >%O%\calib_test\out.txt 2>&1
echo calib_test run=%errorlevel%
