@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\acilive
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" acilive.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\AciCompound.cpp" /Fe:acilive.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_acilive.txt 2>&1
echo build=%errorlevel%
cd /d C:\rx\rfdc_src\tools\acitest
cl /nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" acitest.cpp "C:\rx\rfdc_src\sample\AciChain.cpp" /Fe:acitest_gl.exe /Fo:.\ > build_acitest_gl.txt 2>&1
echo build_gl=%errorlevel%
