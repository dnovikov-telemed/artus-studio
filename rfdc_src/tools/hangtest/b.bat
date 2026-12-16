@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\hangtest
cl /nologo /O2 /utf-8 hangtest.cpp /Fe:hangtest.exe /link user32.lib > build.txt 2>&1
echo exit=%errorlevel%
