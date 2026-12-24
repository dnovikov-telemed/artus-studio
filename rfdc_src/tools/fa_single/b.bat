@echo off
rem 24.12c (TASK_artus_studio_fa_single.md): fa_ref.exe (296bbdf, tools\fa_single\ref) and fa_new.exe (rfdc_src\sample) from fa_single.cpp
rem What to run: first line of run.txt in this folder: build, hash, table, avx (dumpbin of AciSimdAvx2.obj)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d C:\rx\rfdc_src\tools\fa_single
set MODE=build
if exist run.txt for /f "tokens=1" %%a in (run.txt) do set MODE=%%a
echo mode=%MODE%
if not exist objref mkdir objref
if not exist objnew mkdir objnew
if not exist C:\rx\results\fa_single mkdir C:\rx\results\fa_single
set CLF=/nologo /O2 /MD /EHsc /std:c++17 /fp:precise /utf-8 /DUNICODE /D_UNICODE /DNDEBUG
if "%MODE%"=="avx" goto avx
if not exist fa_ref.exe (
cl %CLF% /arch:AVX2 /c ref\AciSimdAvx2.cpp /Fo:objref\ > build_ref_avx2.txt 2>&1
cl %CLF% /DFA_REF /I"C:\rx\rfdc_src\tools\fa_single\ref" fa_single.cpp ref\AciCompound.cpp ref\AciHilbert.cpp ref\AciChain.cpp ref\FrameAvg.cpp ref\AciSimd.cpp objref\AciSimdAvx2.obj /Fe:fa_ref.exe /Fo:objref\ > build_ref.txt 2>&1
)
if exist fa_new.exe del fa_new.exe
cl %CLF% /arch:AVX2 /c "C:\rx\rfdc_src\sample\AciSimdAvx2.cpp" /Fo:objnew\ > build_new_avx2.txt 2>&1
cl %CLF% /I"C:\rx\rfdc_src\sample" fa_single.cpp "C:\rx\rfdc_src\sample\AciCompound.cpp" "C:\rx\rfdc_src\sample\AciHilbert.cpp" "C:\rx\rfdc_src\sample\AciChain.cpp" "C:\rx\rfdc_src\sample\FrameAvg.cpp" "C:\rx\rfdc_src\sample\AciSimd.cpp" objnew\AciSimdAvx2.obj /Fe:fa_new.exe /Fo:objnew\ > build_new.txt 2>&1
if not exist fa_ref.exe echo build ref FAILED
if not exist fa_new.exe echo build new FAILED
if not exist fa_new.exe exit /b 1
if not exist fa_ref.exe exit /b 1
echo build=ok
if "%MODE%"=="build" exit /b 0
if "%MODE%"=="table" goto table
C:\rx\rfdc_src\tools\fa_single\fa_ref.exe hash C:\rx\results\fa_single > fa_ref_hash_out.txt 2>&1
echo ref=%errorlevel%
C:\rx\rfdc_src\tools\fa_single\fa_new.exe hash C:\rx\results\fa_single > fa_new_hash_out.txt 2>&1
echo new=%errorlevel%
fc /b C:\rx\results\fa_single\ref_hash.txt C:\rx\results\fa_single\new_hash.txt > fc_hash.txt 2>&1
echo fc=%errorlevel%
exit /b 0
:table
C:\rx\rfdc_src\tools\fa_single\fa_new.exe table C:\rx\results\fa_single > fa_new_table_out.txt 2>&1
echo table=%errorlevel%
exit /b 0
:avx
rem item 8: what AciSimdAvx2.obj (built /arch:AVX2) defines - only its own kernels may be there (no inline functions of shared headers)
dumpbin /symbols C:\rx\rfdc_src\sample\x64\Release\AciSimdAvx2.obj > avx_symbols.txt 2>&1
echo dumpbin=%errorlevel%
exit /b 0
