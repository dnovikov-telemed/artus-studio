@echo off
rem 22.12f (TASK_artus_studio_speed.md): vectorization report of AciCompound.cpp / AciChain.cpp (which loops MSVC vectorizes)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed_vec
cl /nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG /Qvec-report:2 /c "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" > vec_report.txt 2>&1
echo build=%errorlevel%
