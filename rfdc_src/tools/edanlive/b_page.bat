@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\edanlive
cl /nologo /O2 /MD /EHsc /std:c++17 /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\sample" edanpage.cpp "C:\rx\rfdc_src\sample\ScEdanPage.cpp" "C:\rx\rfdc_src\sample\EdanChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\ScDarkUi.cpp" /Fe:edanpage.exe /Fo:.\ /link user32.lib gdi32.lib comctl32.lib uxtheme.lib > build_edanpage.txt 2>&1
echo build=%errorlevel%
