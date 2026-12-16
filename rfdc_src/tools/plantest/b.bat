@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\rx\rfdc_src\tools\plantest
cl /nologo /EHsc /O2 /utf-8 /std:c++17 /I. /I..\..\sample plantest.cpp ..\..\sample\ScPlan.cpp /Fe:plantest.exe