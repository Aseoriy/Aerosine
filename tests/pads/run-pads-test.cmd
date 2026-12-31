@echo off
rem Kerosene - tests for src\pads.cpp (controllers), without the game. Needs the same Visual Studio as build.bat.
rem
rem   tests\pads\run-pads-test.cmd         the GameInput filter (on a fake layer: found the way larp leaves the game's
rem                                        imports, d-pad / A / B left out while the menu is open, back by themselves
rem                                        0.4 s later, shared by a second copy after a hot reload), the HID reader
rem                                        thread starting and stopping by itself, and the Xbox-pad emulation on a
rem                                        fake layer that imports XInput (fake_layer.dll)
rem                                        and a layer that hands the game its pads itself
rem   tests\pads\run-pads-test.cmd live    20 s of what Kerosene reads from your controllers right now: plug in or
rem                                        pair a pad (USB or Bluetooth), press buttons, move the sticks
rem
rem Built in %TEMP%\kerosene-pads-test. Nothing here touches the game, ViceHook or your settings.
setlocal EnableExtensions
cd /d "%~dp0..\.."
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"

where cl >nul 2>&1
if not errorlevel 1 goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS for %%E in (Community Professional Enterprise BuildTools) do (
  if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS (
  echo Visual Studio's C++ compiler was not found ^(the same one build.bat needs^).
  set "RC=1"
  goto end
)
call "%VCVARS%" >nul
:have_cl

set "OUT=%TEMP%\kerosene-pads-test"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE /I"sdk\vicehook\inc" /Isrc /Fo"%OUT%\\" tests\pads\pads_test.cpp /link user32.lib hid.lib setupapi.lib /OUT:"%OUT%\pads_test.exe" > "%OUT%\build.log" 2>&1
if not errorlevel 1 cl /nologo /O2 /MT /LD /DUNICODE /D_UNICODE /Fo"%OUT%\\" tests\pads\fake_layer.cpp /link xinput.lib user32.lib /OUT:"%OUT%\fake_layer.dll" >> "%OUT%\build.log" 2>&1
if errorlevel 1 (
  type "%OUT%\build.log"
  echo.
  echo The test didn't build ^(see above^).
  set "RC=1"
  goto end
)
"%OUT%\pads_test.exe" %1
set "RC=%ERRORLEVEL%"
if "%~1"=="" (
  "%OUT%\pads_test.exe" native
  if errorlevel 1 set "RC=1"
  if not errorlevel 0 set "RC=1"
)
echo.
if "%~1"=="" (if "%RC%"=="0" (echo All pad tests passed.) else (echo Pad tests failed: %RC%.))

:end
if defined PAUSE_AT_END pause
exit /b %RC%
