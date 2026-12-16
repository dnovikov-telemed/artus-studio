@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\fa_order
if not exist objfo mkdir objfo
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" fa_order.cpp "C:\rx\rfdc_src\sample\EdanChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:fa_order.exe /Fo:objfo\ > build_fa_order.txt 2>&1
echo build=%errorlevel%
