@echo off
rem Kerosene research (0.9.2): the game's weather and snow definitions (weather.xml: every weather type and its name,
rem the weather cycles, the remap table) and the weather timecycles, into research\weather\out. Read only on the
rem game folder. Takes a few minutes (it searches every archive).
setlocal
if not defined GAME set "GAME=C:\Games\GTA6"
set "EXE=%~dp0..\vicerpf-src\target\release\vicerpf.exe"
set "OUT=%~dp0out"
if not exist "%EXE%" (echo vicerpf.exe not found & pause & exit /b 1)
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%GAME%"
echo searching the archives for weather files...
"%EXE%" find "%GAME%" "*weather*" > "%OUT%\find.txt" 2> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*timecycle/w_*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*snow*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*fallen*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*precip*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*vfxregioninfo*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*windinfo*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
"%EXE%" find "%GAME%" "*visualsettings*" >> "%OUT%\find.txt" 2>> "%OUT%\find.err"
findstr /i /v /c:".awc" /c:".#" /c:"merryweather" /c:"snowbird" /c:"snowboard" /c:"weathering" /c:"weathervane" /c:".bk2" /c:".zdr" /c:".zft" "%OUT%\find.txt" > "%OUT%\list.txt"
echo extracting...
for /f "usebackq delims=" %%p in ("%OUT%\list.txt") do (
  echo   %%p
  "%EXE%" extract "%%p" -o "%OUT%\raw" >> "%OUT%\extract.log" 2>&1
  "%EXE%" convert "%%p" -o "%OUT%\xml" >> "%OUT%\convert.log" 2>&1
)
cd /d "%~dp0"
echo.
echo Done.
pause
