@echo off
rem 22.12f (TASK_artus_studio_speed.md): speed_test (old 727adb9 in tools\speed\ref vs current sources), report in results\speed
rem What to run: first line of run.txt in this folder: "<mode> [n [preset]]", mode: build (only), cmp, prof, chain, synth, decim, all (cmp + chain + prof)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed
set MODE=build
set A2=
set A3=
if exist run.txt for /f "tokens=1,2,3" %%a in (run.txt) do (set MODE=%%a& set A2=%%b& set A3=%%c)
echo mode=%MODE% %A2% %A3%
if not exist objref mkdir objref
if not exist objnew mkdir objnew
if not exist C:\rx\results\speed mkdir C:\rx\results\speed
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if not exist objref\ref_fa.obj cl %CLF% /c ref_comp.cpp ref_chain.cpp ref_fa.cpp /Fo:objref\ > build_ref.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" speed_test.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" objref\ref_comp.obj objref\ref_chain.obj objref\ref_fa.obj /Fe:speed_test.exe /Fo:objnew\ > build_speed.txt 2>&1
echo build=%errorlevel%
if errorlevel 1 exit /b 1
if "%MODE%"=="build" exit /b 0
if "%MODE%"=="all" goto all
C:\rx\rfdc_src\tools\speed\speed_test.exe %MODE% C:\rx\results\speed %A2% %A3% > speed_%MODE%_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
:all
C:\rx\rfdc_src\tools\speed\speed_test.exe cmp C:\rx\results\speed > speed_cmp_out.txt 2>&1
echo cmp=%errorlevel%
C:\rx\rfdc_src\tools\speed\speed_test.exe chain C:\rx\results\speed > speed_chain_out.txt 2>&1
echo chain=%errorlevel%
C:\rx\rfdc_src\tools\speed\speed_test.exe prof C:\rx\results\speed %A2% > speed_prof_out.txt 2>&1
echo prof=%errorlevel%
