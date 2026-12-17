@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\acilive
cl /nologo /O2 /MD /EHsc /std:c++17 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" acipage.cpp "C:\rx\rfdc_src\sample\ScAciPage.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\ScDarkUi.cpp" /Fe:acipage.exe /Fo:.\ /link user32.lib gdi32.lib comctl32.lib uxtheme.lib > build_acipage.txt 2>&1
echo build=%errorlevel%
