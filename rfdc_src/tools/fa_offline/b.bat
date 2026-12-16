@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\fa_offline
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" fa_offline.cpp "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:"C:\rx\results\tools\fa_offline.exe" /Fo:.\ > build_offline.txt 2>&1
echo offline=%errorlevel%
cl /nologo /O2 /MD /EHsc /std:c++17 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" fatest.cpp "C:\rx\rfdc_src\sample\ScDisplay.cpp" "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:fatest.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib shcore.lib > build_test.txt 2>&1
echo test=%errorlevel%