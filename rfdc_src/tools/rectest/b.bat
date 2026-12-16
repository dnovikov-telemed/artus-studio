@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\rectest
cl /nologo /O2 /MD /EHsc /std:c++17 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" rectest.cpp "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" /Fe:rectest.exe /link strmiids.lib ole32.lib user32.lib > build.txt 2>&1
echo exit=%errorlevel%