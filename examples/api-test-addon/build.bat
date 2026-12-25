@echo off
rem Builds APITest.asi, APITestPartner.asi and APITestOld1, 2 and 3.asi (double-click, or run it from a prompt). Copy all five next to
rem Kerosene.asi in the mods folder, then open Addons > API Test > Run All Automatic Tests. It needs include\kerosene_addon.h.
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
call "%VCVARS%" >nul
where cl >nul 2>&1 || (echo cl.exe is still not available. & goto fail)
:have_cl

cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /I..\..\include api_test_addon.cpp /Fe:APITest.asi /link /NOLOGO
if errorlevel 1 goto fail
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /DAPITEST_PARTNER /I..\..\include api_test_addon.cpp /Fe:APITestPartner.asi /link /NOLOGO
if errorlevel 1 goto fail
rem The same small addon three times, each with the header of an older Kerosene: API 1.1, 1.2 and 1.3.
for %%V in (1 2 3) do (
  cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Iold_api\1.%%V old_addon.cpp /Fe:APITestOld%%V.asi /link /NOLOGO
  if errorlevel 1 goto fail
)
del api_test_addon.obj old_addon.obj APITest*.exp APITest*.lib 2>nul
echo Built APITest.asi, APITestPartner.asi and APITestOld1, 2 and 3.asi: copy all five next to Kerosene.asi
goto done
:fail
echo Build stopped.
set "FAILED=1"
:done
if defined PAUSE_AT_END pause
if defined FAILED exit /b 1
exit /b 0
