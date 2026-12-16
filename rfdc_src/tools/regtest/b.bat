@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\SURFAC~1\AppData\Local\Temp\claude\ba1a5a1771ddda04\bd5679dd-9d4b-4a81-8b24-f592019929e9\scratchpad\regtest"
cl /nologo /O2 /MD /EHsc /std:c++17 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" regtest.cpp "C:\rx\rfdc_src\sample\ScInterp.cpp" /Fe:regtest.exe /link strmiids.lib ole32.lib user32.lib shcore.lib > build.txt 2>&1
echo exit=%errorlevel%
