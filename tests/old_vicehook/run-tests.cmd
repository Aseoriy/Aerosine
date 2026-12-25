@echo off
rem Kerosene - the built Kerosene.asi loads on every older ViceHook it shipped with (old_vicehook_test.cpp says how).
rem
rem   Double-click, or run from a console: tests\old_vicehook\run-tests.cmd [Kerosene.asi]
rem   Without an argument it takes build\Kerosene.asi (build.bat makes it). It needs the same Visual Studio.
rem
rem Everything happens in %TEMP%\kerosene-old-vicehook-test, with stand-ins for ViceHook.dll that do nothing. Your game,
rem its mods folder and your settings are never touched, and Kerosene's scripts don't run.
setlocal EnableExtensions DisableDelayedExpansion
set "HERE=%~dp0"
set "RESULT=1"
for %%I in ("%HERE%..\..\build\Kerosene.asi") do set "ASI=%%~fI"
if not "%~1"=="" set "ASI=%~f1"
if not exist "%ASI%" (
  echo Kerosene.asi not found: "%ASI%"
  echo Run build.bat first, or give the path of a Kerosene.asi.
  goto done
)

rem The compiler, found as build.bat finds it.
where cl >nul 2>&1
if not errorlevel 1 goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (
  echo Visual Studio's C++ compiler was not found. build.bat says what to install.
  goto done
)
call "%VCVARS%" >nul 2>&1
where cl >nul 2>&1
if errorlevel 1 (
  echo The Visual Studio tools loaded, but cl.exe is still not available.
  goto done
)
:have_cl

set "ROOT=%TEMP%\kerosene-old-vicehook-test"
if exist "%ROOT%" rmdir /s /q "%ROOT%"
if exist "%ROOT%" (
  echo Can't empty "%ROOT%": close what uses it, then run this again.
  goto done
)
mkdir "%ROOT%"
cl /nologo /std:c++17 /EHsc /O1 /MT /W4 /WX /D_CRT_SECURE_NO_WARNINGS "%HERE%old_vicehook_test.cpp" /Fo"%ROOT%\\" /Fe"%ROOT%\old_vicehook_test.exe" > "%ROOT%\build.log" 2>&1
if errorlevel 1 (
  type "%ROOT%\build.log"
  echo The test itself didn't build.
  goto done
)
echo Testing "%ASI%"
rem HERE ends with a \, which would eat the closing quote: the dot keeps it.
"%ROOT%\old_vicehook_test.exe" "%ASI%" "%HERE%." "%ROOT%"
set "RESULT=%ERRORLEVEL%"

:done
if "%~1"=="" pause
exit /b %RESULT%
