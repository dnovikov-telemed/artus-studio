@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\fa_order
if not exist objold mkdir objold
if not exist objnew mkdir objnew
if "%1"=="new" goto new
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /I"C:\rx\rfdc_src\tools\fa_order\ref" faref.cpp ref\EdanChain.cpp ref\FrameAvg.cpp /Fe:faref_old.exe /Fo:objold\ > build_faref_old.txt 2>&1
echo old=%errorlevel%
goto end
:new
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /DFA_ORDER_NEW /I"C:\rx\rfdc_src\sample" faref.cpp "C:\rx\rfdc_src\sample\EdanChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" /Fe:faref_new.exe /Fo:objnew\ > build_faref_new.txt 2>&1
echo new=%errorlevel%
:end
