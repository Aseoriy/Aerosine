@echo off
rem Builds StreetRace.asi (double-click, or run it from a prompt). Then copy StreetRace.asi next to Kerosene.asi
rem in the mods folder. It needs only include\kerosene_addon.h: no ViceHook SDK, and no sounds or pictures to copy.
setlocal
cd /d "%~dp0"
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"
rem The compiler: from an x64 Native Tools prompt, or found with vswhere like Kerosene's own build.bat.
where cl >nul 2>&1 && goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
rem Delayed expansion (!VSWHERE!) keeps the "Program Files (x86)" path from breaking the command line.
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (echo Visual Studio's C++ compiler was not found: install "Desktop development with C++", or run this from an x64 Native Tools prompt. & goto fail)
call "%VCVARS%" >nul 2>nul
where cl >nul 2>&1 || (echo cl.exe is still not available. & goto fail)
:have_cl

rem *.cpp: every source file in this folder, so a new one of yours is built too. /MP builds them side by side. /W4: all useful warnings.
rem /DNOMINMAX: windows.h would break std::min. /D_CRT_SECURE_NO_WARNINGS: _wfopen is fine as it's used here.
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /W4 /MP /EHsc /MT /LD /utf-8 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /I..\..\include /Fobuild\ *.cpp /Fe:StreetRace.asi /link /NOLOGO /IMPLIB:build\StreetRace.lib
if errorlevel 1 goto fail
echo Built StreetRace.asi: copy it next to Kerosene.asi
goto done
:fail
echo Build stopped.
set "FAILED=1"
:done
if defined PAUSE_AT_END pause
if defined FAILED exit /b 1
exit /b 0
