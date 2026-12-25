@echo off
rem Kerosene research (0.9.2): the game's vehicle definitions, for every variant (police, taxi...) and exact categories.
rem Reads your game folder with vicerpf (read only) and writes research\vehicles\. Takes a few minutes.
setlocal
cd /d "%~dp0"
if not defined GAME set "GAME=C:\Games\GTA6"
set "EXE=%~dp0..\vicerpf-src\target\release\vicerpf.exe"
if not exist "%EXE%" (echo vicerpf.exe not found: run research\find_scripts.cmd once to build it. & pause & exit /b 1)
if not exist "%GAME%" (echo Game folder not found: edit GAME in this file. & pause & exit /b 1)
where python >nul 2>&1 || (echo Python 3 not found. & pause & exit /b 1)
python "%~dp0extract_vehicle_data.py" "%GAME%" "%EXE%"
echo.
echo Done.
pause
