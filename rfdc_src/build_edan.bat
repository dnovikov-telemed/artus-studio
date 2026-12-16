@echo off
rem Edan chain 2026-12-11: ArtUs Studio Release x64, incremental build (not Rebuild: Rebuild deletes artus_rf_data_control.exe)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set USGFWSDK=C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWSDK
set USGFWDDK=C:\rx\sdk\USGFW2 SDK 4.4.1b60\SDK\include\USGFWDDK
set DSHOWBASECLASSES=C:\rx\dshow\Windows-classic-samples\Samples\Win7Samples\multimedia\directshow\baseclasses
cd /d C:\rx\rfdc_src
msbuild sample.sln /t:sample /p:Configuration=Release /p:Platform=x64 /m /nologo /v:minimal > build_edan.log 2>&1
echo msbuild=%errorlevel%
