@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\edantest
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" edantest.cpp "C:\rx\rfdc_src\sample\EdanChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:edantest.exe /Fo:.\ > build_edantest.txt 2>&1
echo build=%errorlevel%
