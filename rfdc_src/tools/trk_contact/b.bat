@echo off
rem 24.12 (TASK_artus_studio_tracking_contact.md): trk_contact (1cdc1f2 in tools\trk_contact\ref vs current sources), report in results\tracking_contact
rem What to run: first line of run.txt in this folder: mode build (only), cmp, scen, all (cmp + scen)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\trk_contact
set MODE=build
if exist run.txt for /f "tokens=1" %%a in (run.txt) do set MODE=%%a
echo mode=%MODE%
if not exist objref mkdir objref
if not exist objnew mkdir objnew
if not exist C:\rx\results\tracking_contact mkdir C:\rx\results\tracking_contact
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if not exist objref\ref_comp.obj cl %CLF% /c ref_comp.cpp /Fo:objref\ > build_ref.txt 2>&1
if exist trk_contact.exe del trk_contact.exe
cl %CLF% /I"C:\rx\rfdc_src\sample" trk_contact.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" objref\ref_comp.obj /Fe:trk_contact.exe /Fo:objnew\ > build_trk_contact.txt 2>&1
echo build=%errorlevel%
if not exist trk_contact.exe exit /b 1
if "%MODE%"=="build" exit /b 0
if "%MODE%"=="cmp" C:\rx\rfdc_src\tools\trk_contact\trk_contact.exe cmp C:\rx\results\tracking_contact > trk_contact_cmp_out.txt 2>&1
if "%MODE%"=="all" C:\rx\rfdc_src\tools\trk_contact\trk_contact.exe cmp C:\rx\results\tracking_contact > trk_contact_cmp_out.txt 2>&1
if "%MODE%"=="scen" C:\rx\rfdc_src\tools\trk_contact\trk_contact.exe scen C:\rx\results\tracking_contact > trk_contact_scen_out.txt 2>&1
if "%MODE%"=="all" C:\rx\rfdc_src\tools\trk_contact\trk_contact.exe scen C:\rx\results\tracking_contact > trk_contact_scen_out.txt 2>&1
echo run=%errorlevel%
exit /b 0
