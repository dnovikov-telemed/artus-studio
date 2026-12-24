@echo off
rem 24.12 (TASK_artus_studio_speed2.md): speed_rt built with ScDisplay / AciChain / AciCompound of 752155c (before this task) - the "before" column.
rem The headers of this folder come first (/I), the other files (ScInterp, ScRecorder, ScPlan, FrameAvg) are not changed by the task.
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed_rt_head
if exist speed_rt_head.exe del speed_rt_head.exe
cl/nologo /O2 /GL /MD /EHsc /std:c++17 /fp:precise /DWIN32 /D_WINDOWS /DNDEBUG /D_AFXDLL /DUNICODE /D_UNICODE /utf-8 /I"C:\rx\rfdc_src\tools\speed_rt_head" /I"C:\rx\rfdc_src\sample" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK\include" /I"C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK\include" /I"C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses" C:\rx\rfdc_src\tools\speed_rt\speed_rt.cpp ScDisplay.cpp "C:\rx\rfdc_src\sample\ScRecorder.cpp" "C:\rx\rfdc_src\sample\ScInterp.cpp" "C:\rx\rfdc_src\sample\ScPlan.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" AciChain.cpp AciCompound.cpp "C:\rx\rfdc_src\sample\AciSimd.cpp" /Fe:speed_rt_head.exe /Fo:.\ /link strmiids.lib ole32.lib user32.lib gdi32.lib shcore.lib > build_speed_rt_head.txt 2>&1
echo build=%errorlevel%
if not exist speed_rt_head.exe exit /b 1
if not exist C:\rx\results\speed2\rt_head mkdir C:\rx\results\speed2\rt_head
C:\rx\rfdc_src\tools\speed_rt_head\speed_rt_head.exe C:\rx\results\speed2\rt_head C:\rx\rfdc_src\tools\speed_rt_head\cases.txt > speed_rt_head_out.txt 2>&1
echo run=%errorlevel%
