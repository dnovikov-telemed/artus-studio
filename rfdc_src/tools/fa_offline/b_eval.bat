@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\fa_offline
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" fa_eval.cpp "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:"C:\rx\results\tools\fa_eval.exe" /Fo:.\ > build_eval.txt 2>&1
echo eval=%errorlevel%
