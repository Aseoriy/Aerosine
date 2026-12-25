@echo off
rem Kerosene research (0.9.2), step 2: the whole vehicle metadata archive (every vehicleinfo, the recipe, livery and
rem parts tables), decoded raw and as XML, into research\vehicles\meta. Read only on the game folder. Takes a minute.
setlocal
if not defined GAME set "GAME=C:\Games\GTA6"
set "EXE=%~dp0..\vicerpf-src\target\release\vicerpf.exe"
set "OUT=%~dp0meta"
set "ARC=packs.rpf/packs/base/data/vehicles/vehicle_metadata.rpf"
if not exist "%EXE%" (echo vicerpf.exe not found & pause & exit /b 1)
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%GAME%"
echo listing...
"%EXE%" ls "%ARC%" -r -l > "%OUT%\ls.txt" 2> "%OUT%\ls.err"
echo extracting...
"%EXE%" extract "%ARC%" -o "%OUT%\raw" -r > "%OUT%\extract.log" 2>&1
echo converting...
"%EXE%" convert "%ARC%" -o "%OUT%\xml" -r > "%OUT%\convert.log" 2>&1
"%EXE%" cat "%ARC%/lowline/vehicleinfo.zmt" > "%OUT%\lowline_vehicleinfo.bin" 2> "%OUT%\cat.err"
cd /d "%~dp0"
echo.
echo Done.
pause
