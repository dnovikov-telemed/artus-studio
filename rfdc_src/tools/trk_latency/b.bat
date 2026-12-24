@echo off
rem 24.12 (TASK_artus_studio_tracking_latency.md): trk_latency (48bb952 in tools\trk_latency\ref vs current sources), report in results\tracking_latency
rem What to run: first line of run.txt in this folder: "<mode> [n]", mode: build (only), cmp, prof, dump, all (cmp + prof + dump)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\trk_latency
set MODE=build
set A2=
if exist run.txt for /f "tokens=1,2" %%a in (run.txt) do (set MODE=%%a& set A2=%%b)
echo mode=%MODE% %A2%
if not exist objref mkdir objref
if not exist objnew mkdir objnew
if not exist C:\rx\results\tracking_latency mkdir C:\rx\results\tracking_latency
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if not exist objref\ref_comp.obj cl %CLF% /c ref_comp.cpp /Fo:objref\ > build_ref.txt 2>&1
if exist trk_latency.exe del trk_latency.exe
cl %CLF% /I"C:\rx\rfdc_src\sample" trk_latency.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" objref\ref_comp.obj /Fe:trk_latency.exe /Fo:objnew\ > build_trk_latency.txt 2>&1
echo build=%errorlevel%
if not exist trk_latency.exe exit /b 1
if "%MODE%"=="build" exit /b 0
if "%MODE%"=="all" goto all
C:\rx\rfdc_src\tools\trk_latency\trk_latency.exe %MODE% C:\rx\results\tracking_latency %A2% > trk_latency_%MODE%_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
:all
C:\rx\rfdc_src\tools\trk_latency\trk_latency.exe cmp C:\rx\results\tracking_latency > trk_latency_cmp_out.txt 2>&1
echo cmp=%errorlevel%
C:\rx\rfdc_src\tools\trk_latency\trk_latency.exe prof C:\rx\results\tracking_latency %A2% > trk_latency_prof_out.txt 2>&1
echo prof=%errorlevel%
C:\rx\rfdc_src\tools\trk_latency\trk_latency.exe dump C:\rx\results\tracking_latency > trk_latency_dump_out.txt 2>&1
echo dump=%errorlevel%
