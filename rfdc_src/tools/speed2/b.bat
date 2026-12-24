@echo off
rem 24.12d (TASK_artus_studio_speed2.md): speed2 (752155c in tools\speed2\ref vs current sources), report in results\speed2
rem What to run: first line of run.txt in this folder: mode build (only), cmp, prof, ax, all (cmp + prof)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\speed2
set MODE=build
if exist run.txt for /f "tokens=1" %%a in (run.txt) do set MODE=%%a
echo mode=%MODE%
if not exist objref mkdir objref
if not exist objnew mkdir objnew
if not exist C:\rx\results\speed2 mkdir C:\rx\results\speed2
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if not exist objref\ref_comp.obj cl %CLF% /c ref_comp.cpp /Fo:objref\ > build_ref.txt 2>&1
if exist speed2.exe del speed2.exe
cl %CLF% /arch:AVX2 /c "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:objnew\ > build_avx2.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" speed2.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" objnew\AciSimdAvx2.obj objref\ref_comp.obj /Fe:speed2.exe /Fo:objnew\ > build_speed2.txt 2>&1
echo build=%errorlevel%
if not exist speed2.exe exit /b 1
if "%MODE%"=="build" exit /b 0
if "%MODE%"=="all" goto all
C:\rx\rfdc_src\tools\speed2\speed2.exe %MODE% C:\rx\results\speed2 > speed2_%MODE%_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
:all
C:\rx\rfdc_src\tools\speed2\speed2.exe cmp C:\rx\results\speed2 > speed2_cmp_out.txt 2>&1
echo cmp=%errorlevel%
C:\rx\rfdc_src\tools\speed2\speed2.exe prof C:\rx\results\speed2 > speed2_prof_out.txt 2>&1
echo prof=%errorlevel%
