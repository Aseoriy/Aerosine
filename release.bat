@echo off
rem Aerosine (a fork of Kerosene) - make the ready-to-install release zips: dist\Aerosine-<version>-victory-darner.zip and dist\Aerosine-<version>-larp.zip
rem
rem   Double-click this file.
rem
rem It builds Aerosine.asi (build.bat), then makes two zips of the same build, same version:
rem   dist\Aerosine-<version>-victory-darner.zip  VIctory, foxhound, darner: mods\ (ViceHook.dll, Aerosine.asi, Aerosine\)
rem   dist\Aerosine-<version>-larp.zip            larp (CNF), laid out like larp's own folder: bin\xinput1_4.dll
rem                                               (ViceHook's loader for larp) and the same mods\. The same zip
rem                                               is for GIMZZY's build, larp-amd, Nerr and Vodka: install.bat
rem                                               puts the loader in Nerr's runtime\bin, or beside vodka.exe
rem each with install.bat (the installer: finds the emulator's folder, copies Aerosine in, moves second copies out),
rem update.bat (the updater: downloads the newest release and runs its install.bat for every copy; also put in the
rem Aerosine folder, with the copy of install.bat it uses to find Aerosine, Aerosine\updater\install.bat),
rem its install guide, the changelog and the licences. dist\Aerosine-<version>-SHA256SUMS.txt lists both zips'
rem SHA-256: attach it to the release with the zips (update.bat installs nothing it can't check against it).
rem Both zips are for Linux too (0.12.1, #42): install.sh and update.sh beside install.bat and update.bat do the same
rem under Wine and Proton (Aerosine/update.sh and Aerosine/updater/install.sh too). Same files, so no Linux zips.
rem ViceHook is not built here:
rem put the files you ship at build\ViceHook.dll and build\xinput1_4.dll, or set VICEHOOK_DLL and
rem VICEHOOK_LOADER to their paths.
setlocal EnableExtensions
cd /d "%~dp0"
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"

rem ---- Version, from src\version.h -------------------------------------------------------------
set "VER="
for /f "tokens=3" %%V in ('findstr /c:"AEROSINE_VERSION_STRING" src\version.h') do set "VER=%%~V"
if not defined VER (echo Could not read the version from src\version.h & goto fail)
echo Aerosine %VER%

rem ---- 1. Build ---------------------------------------------------------------------------------
rem .\build.bat, not build.bat: with NoDefaultCurrentDirectoryInExePath set, cmd only runs a file from this folder by its path.
rem AEROSINE_SIGNED (0.15.0): a folder with the signed Aerosine.asi (tools\get_signed.ps1 fetches it). Nothing is built
rem then: the zips get that file. The release script sets it. Without it the zips are for testing: their Aerosine.asi isn't
rem signed, and tools\publish_release.ps1 refuses them.
set "KASI=%~dp0build\Aerosine.asi"
if defined AEROSINE_SIGNED goto signed_files
cmd /d /c ".\build.bat < nul"
if errorlevel 1 goto fail
goto have_files
:signed_files
for %%I in ("%AEROSINE_SIGNED%") do set "AEROSINE_SIGNED=%%~fI"
if not exist "%AEROSINE_SIGNED%\Aerosine.asi" (echo "%AEROSINE_SIGNED%" has no Aerosine.asi & goto fail)
set "KASI=%AEROSINE_SIGNED%\Aerosine.asi"
powershell -NoProfile -Command "$s = Get-AuthenticodeSignature -LiteralPath $env:KASI; if ($s.Status -ne 'Valid') { Write-Host ($env:KASI + ' is not signed: ' + $s.Status); exit 1 }" || goto fail
echo Using the signed "%KASI%".
:have_files
if not exist "%KASI%" (echo "%KASI%" is missing & goto fail)

rem ---- 1b. No developer lab in a release (0.12.0) ----------------------------------------------------------------------
rem build.bat above builds without src\lab.cpp's lab (only "build.bat lab" builds it in). Its screen capture and key
rem presses are what antivirus engines flag a DLL as remote-control malware for, so an Aerosine.asi that still imports
rem them is never zipped.
for %%F in (SendInput PrintWindow StretchBlt) do (
  findstr /m /c:"%%F" "%KASI%" >nul && (echo Aerosine.asi imports %%F: it has the developer lab in it. Nothing was zipped. & goto fail)
)
echo No developer lab in Aerosine.asi.
rem The scripts in the zips never bypass PowerShell's execution policy (0.12.0): it covers script files, never the
rem -Command calls they make, so the flag only made them look like a dropper to antivirus engines.
findstr /m /i /c:"ExecutionPolicy" release\install.bat release\update.bat >nul && (echo release\install.bat or update.bat has -ExecutionPolicy in it. Nothing was zipped. & goto fail)
rem Dr.Web calls a script with about 50 or more lines that set a variable named in 5 or more capitals (set "NOPAUSE=...)
rem BAT.Obfuscated.10, and then both zips and Kerosene Installer too. An underscore in the name (NO_PAUSE) is enough.
for %%S in (release\install.bat release\update.bat) do (
  powershell -NoProfile -Command "if ([regex]::Matches([IO.File]::ReadAllText('%%S'),'set \x22[A-Z]{5,}=').Count -gt 30) { exit 1 }" || (echo %%S sets too many variables named in capitals only: Dr.Web takes it for an obfuscated script. Put an underscore in the new names. Nothing was zipped. & goto fail)
)
rem The Linux scripts (0.12.1): LF line endings and plain ASCII, or bash stops at the first CR ($'\r': command not
rem found). .gitattributes keeps them LF in a checkout; this catches an editor that changed them.
for %%S in (release\install.sh release\update.sh) do (
  if not exist "%%S" (echo %%S is missing. Nothing was zipped. & goto fail)
  powershell -NoProfile -Command "$b=[IO.File]::ReadAllBytes('%%S'); if (($b | Where-Object { $_ -eq 13 -or $_ -gt 127 }).Count) { exit 1 }" || (echo %%S has Windows line endings or non-ASCII characters: run "git add --renormalize release" or save it with LF. Nothing was zipped. & goto fail)
)

rem ---- 2. ViceHook.dll ----------------------------------------------------------------------------
if "%VICEHOOK_DLL%"=="" set "VICEHOOK_DLL=%~dp0build\ViceHook.dll"
if not exist "%VICEHOOK_DLL%" (
  echo ViceHook.dll not found at %VICEHOOK_DLL%
  echo Put the ViceHook.dll to ship at build\ViceHook.dll, or set VICEHOOK_DLL.
  goto fail
)
if "%VICEHOOK_LOADER%"=="" set "VICEHOOK_LOADER=%~dp0build\xinput1_4.dll"
if not exist "%VICEHOOK_LOADER%" (
  echo ViceHook's loader for larp, Nerr and Vodka not found at %VICEHOOK_LOADER%
  echo Build ViceHook's ViceHookLoader target and put xinput1_4.dll at build\xinput1_4.dll, or set VICEHOOK_LOADER.
  goto fail
)

rem ---- 2b. Version info on everything the zips ship (0.12.0) -----------------------------------------------------------
rem A DLL with no publisher, product or version is one of the signals antivirus engines weigh against it, so every
rem release names what it is: Aerosine.asi's version info must match src\version.h (src\Aerosine.rc, built in by
rem build.bat), and ViceHook.dll and its loader must carry ViceHook's (src\version.rc and loader\xinput1_4.rc in
rem ViceHook's source; every official release has them). Windows' own reader checks them, as Properties shows them.
powershell -NoProfile -Command "$ok = $true; $k = (Get-Item -LiteralPath $env:KASI).VersionInfo; if ($k.ProductName -ne 'Aerosine' -or $k.ProductVersion -ne $env:VER -or $k.FileVersion -ne $env:VER -or -not $k.FileDescription -or -not $k.CompanyName -or -not $k.LegalCopyright -or $k.OriginalFilename -ne 'Aerosine.asi') { Write-Host ('Aerosine.asi has the version info [' + $k.ProductName + ' ' + $k.ProductVersion + ', ' + $k.FileDescription + '], not Aerosine ' + $env:VER + ' with its description, publisher and copyright: build.bat builds it in with rc.exe from the Windows SDK (Desktop development with C++).'); $ok = $false }; foreach ($f in @($env:VICEHOOK_DLL, $env:VICEHOOK_LOADER)) { $v = (Get-Item -LiteralPath $f).VersionInfo; if ($v.ProductName -ne 'ViceHook' -or -not $v.ProductVersion) { Write-Host ($f + ' has no ViceHook version info: run update_vicehook.cmd (the official release).'); $ok = $false } }; if (-not $ok) { exit 1 }" || goto fail
echo Version info: Aerosine %VER% on Aerosine.asi (description, publisher, copyright), ViceHook's on ViceHook.dll and its loader.
echo  (Explorer's Properties ^> Details shows it for .dll and .exe files only, never for an .asi: rename a copy to .dll to see it.)

rem ---- 2c. The newest ViceHook (0.14.2) ---------------------------------------------------------------------------
rem The zips ship the newest official ViceHook release: tools\check_vicehook_latest.ps1 stops here when GitHub has a
rem newer one than build\ViceHook.dll (update_vicehook.cmd brings it in) or when the DLL, its loader and sdk\vicehook\VERSION
rem disagree. Offline it only says so; KEROSENE_VICEHOOK_PIN=1 ships an older ViceHook on purpose.
powershell -NoProfile -File "%~dp0tools\check_vicehook_latest.ps1" -Dll "%VICEHOOK_DLL%" -Loader "%VICEHOOK_LOADER%" || goto fail

rem SDL 3 for the larp zip (sdl3\SDL3.dll): install.bat puts it into larp's bin only when there is none (tools\get_sdl3.cmd).
call "%~dp0tools\get_sdl3.cmd" || goto fail

rem ---- 3. Lay out the packages ----------------------------------------------------------------
set "NAME=Aerosine-%VER%-victory-darner"
set "LNAME=Aerosine-%VER%-larp"
set "STAGE=%~dp0dist\%NAME%"
set "LSTAGE=%~dp0dist\%LNAME%"
rem A window open in one of these folders keeps the empty folder: fine. A file that stays would end up in a zip.
for %%D in ("%STAGE%" "%LSTAGE%") do if exist "%%~D" rmdir /s /q "%%~D" 2>nul
for %%D in ("%STAGE%" "%LSTAGE%") do dir /s /b /a-d "%%~D" >nul 2>&1 && (echo Files in "%%~D" are in use: close what has them open, then run this again. Nothing was zipped. & goto fail)
set "SUMS=dist\Aerosine-%VER%-SHA256SUMS.txt"
for %%Z in ("dist\%NAME%.zip" "dist\%LNAME%.zip" "%SUMS%") do if exist "%%~Z" del /q "%%~Z"
mkdir "%STAGE%\mods\Aerosine" "%STAGE%\licenses" || goto fail
copy /y "%KASI%" "%STAGE%\mods\Aerosine.asi" >nul || goto fail
copy /y "%VICEHOOK_DLL%" "%STAGE%\mods\ViceHook.dll" >nul || goto fail
xcopy /e /i /q /y data "%STAGE%\mods\Aerosine" >nul || goto fail
copy /y CHANGELOG.md "%STAGE%\CHANGELOG.md" >nul || goto fail
rem Aerosine's licence (MIT, with Kerosene's copyright kept) and Kerosene's own, unchanged: Aerosine is its fork.
copy /y LICENSE "%STAGE%\licenses\Aerosine-LICENSE.txt" >nul || goto fail
copy /y release\Kerosene-LICENSE.txt "%STAGE%\licenses\Kerosene-LICENSE.txt" >nul || goto fail
copy /y sdk\vicehook\LICENSE "%STAGE%\licenses\ViceHook-LICENSE.txt" >nul || goto fail
copy /y sdk\vicehook\NOTICE.md "%STAGE%\licenses\ViceHook-NOTICE.md" >nul || goto fail
copy /y release\THIRD-PARTY.txt "%STAGE%\licenses\THIRD-PARTY.txt" >nul || goto fail
rem update.bat in the Aerosine folder, so every install has it, with the installer it uses to find Aerosine's copies.
copy /y release\update.bat "%STAGE%\mods\Aerosine\update.bat" >nul || goto fail
copy /y release\update.sh "%STAGE%\mods\Aerosine\update.sh" >nul || goto fail
mkdir "%STAGE%\mods\Aerosine\updater" || goto fail
copy /y release\install.bat "%STAGE%\mods\Aerosine\updater\install.bat" >nul || goto fail
copy /y release\install.sh "%STAGE%\mods\Aerosine\updater\install.sh" >nul || goto fail
rem The larp package: the same mods, changelog and licences, plus bin\xinput1_4.dll.
xcopy /e /i /q /y "%STAGE%" "%LSTAGE%" >nul || goto fail
mkdir "%LSTAGE%\bin" || goto fail
copy /y "%VICEHOOK_LOADER%" "%LSTAGE%\bin\xinput1_4.dll" >nul || goto fail
rem Not in bin\: copying the zip's bin by hand must never replace a layer's own SDL3.dll.
mkdir "%LSTAGE%\sdl3" || goto fail
copy /y build\sdl3\SDL3.dll "%LSTAGE%\sdl3\SDL3.dll" >nul || goto fail
copy /y build\sdl3\LICENSE.txt "%LSTAGE%\licenses\SDL3-LICENSE.txt" >nul || goto fail
copy /y release\INSTALL.txt "%STAGE%\INSTALL.txt" >nul || goto fail
copy /y release\INSTALL-larp.txt "%LSTAGE%\INSTALL.txt" >nul || goto fail
rem The installer is the same file in both zips: it sees bin\xinput1_4.dll beside it in the larp zip.
copy /y release\install.bat "%STAGE%\install.bat" >nul || goto fail
copy /y release\install.bat "%LSTAGE%\install.bat" >nul || goto fail
copy /y release\update.bat "%STAGE%\update.bat" >nul || goto fail
copy /y release\update.bat "%LSTAGE%\update.bat" >nul || goto fail
rem The same for Linux: install.sh and update.sh (0.12.1, #42).
for %%D in ("%STAGE%" "%LSTAGE%") do (
  copy /y release\install.sh "%%~D\install.sh" >nul || goto fail
  copy /y release\update.sh "%%~D\update.sh" >nul || goto fail
)
rem The version goes into the install guides' first line, the installer and the updater (every copy).
for %%P in ("%STAGE%\INSTALL.txt" "%LSTAGE%\INSTALL.txt" "%STAGE%\install.bat" "%LSTAGE%\install.bat" "%STAGE%\update.bat" "%LSTAGE%\update.bat" "%STAGE%\mods\Aerosine\update.bat" "%LSTAGE%\mods\Aerosine\update.bat" "%STAGE%\mods\Aerosine\updater\install.bat" "%LSTAGE%\mods\Aerosine\updater\install.bat" "%STAGE%\install.sh" "%LSTAGE%\install.sh" "%STAGE%\update.sh" "%LSTAGE%\update.sh" "%STAGE%\mods\Aerosine\update.sh" "%LSTAGE%\mods\Aerosine\update.sh" "%STAGE%\mods\Aerosine\updater\install.sh" "%LSTAGE%\mods\Aerosine\updater\install.sh") do (
  powershell -NoProfile -Command "$p='%%~P'; (Get-Content -Raw $p).Replace('{VERSION}','%VER%') | Set-Content -NoNewline $p" || goto fail
)

rem The .sh files must still be LF after that (Set-Content -NoNewline writes the text as it was read).
for /r "%~dp0dist" %%S in (*.sh) do (
  powershell -NoProfile -Command "if ([IO.File]::ReadAllText('%%S').Contains([char]13)) { exit 1 }" || (echo %%S got Windows line endings. Nothing was zipped. & goto fail)
)

rem ---- 3b. Nothing but Aerosine's own files --------------------------------------------------------
rem ViceMenu (ViceHook's own menu) is never part of Aerosine, and Aerosine.asi is the only plugin a zip carries.
for %%D in ("%STAGE%" "%LSTAGE%") do (
  dir /s /b "%%~D\*ViceMenu*" >nul 2>&1 && (echo %%~D has a ViceMenu file in it: ViceMenu is never shipped with Aerosine. Nothing was zipped. & goto fail)
)
for /r "%STAGE%" %%A in (*.asi) do if /i not "%%~nxA"=="Aerosine.asi" (echo %%A: Aerosine.asi is the only plugin the zips carry. Nothing was zipped. & goto fail)
for /r "%LSTAGE%" %%A in (*.asi) do if /i not "%%~nxA"=="Aerosine.asi" (echo %%A: Aerosine.asi is the only plugin the zips carry. Nothing was zipped. & goto fail)

rem kit-remap.tsv (the outfit covers' table for the Content Filter) is never shipped: it stays beside the menu on the
rem owner's PC only. data\ may have one in it, so it is taken out of the stage, and the zips are checked again below.
for /r "%STAGE%" %%K in (kit-remap*.tsv) do del /f /q "%%K"
for /r "%LSTAGE%" %%K in (kit-remap*.tsv) do del /f /q "%%K"
for %%D in ("%STAGE%" "%LSTAGE%") do (
  dir /s /b "%%~D\*kit-remap*" >nul 2>&1 && (echo %%~D has kit-remap.tsv in it: it is never shipped. Nothing was zipped. & goto fail)
)

rem ---- 4. Zip -----------------------------------------------------------------------------------
rem Windows 10 and 11 ship tar.exe, which writes a standard zip.
tar -a -c -f "%~dp0dist\%NAME%.zip" -C "%STAGE%" install.bat update.bat install.sh update.sh INSTALL.txt CHANGELOG.md mods licenses || goto fail
tar -a -c -f "%~dp0dist\%LNAME%.zip" -C "%LSTAGE%" install.bat update.bat install.sh update.sh INSTALL.txt CHANGELOG.md bin sdl3 mods licenses || goto fail
rem The SHA-256 list update.bat checks every download against (the sha256sum format: "<hash>  <file>").
powershell -NoProfile -Command "$d='%~dp0dist'; $o=@(); foreach ($n in @('%NAME%.zip','%LNAME%.zip')) { $o += (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $d $n)).Hash.ToLower() + '  ' + $n }; [IO.File]::WriteAllLines((Join-Path $d 'Aerosine-%VER%-SHA256SUMS.txt'), [string[]]$o)" || goto fail
if not exist "%SUMS%" goto fail
rem The zips themselves: Aerosine.asi and the Aerosine folder in mods\, and never kit-remap.tsv.
for %%Z in ("dist\%NAME%.zip" "dist\%LNAME%.zip") do (
  tar -t -f "%%~Z" > "%~dp0dist\zip-list.txt" || goto fail
  findstr /i /c:"kit-remap" "%~dp0dist\zip-list.txt" >nul && (echo %%~Z has kit-remap.tsv in it: it is never shipped. Delete the zips. & goto fail)
  findstr /x /c:"mods/Aerosine.asi" "%~dp0dist\zip-list.txt" >nul || (echo %%~Z has no mods/Aerosine.asi. & goto fail)
  findstr /b /c:"mods/Aerosine/" "%~dp0dist\zip-list.txt" >nul || (echo %%~Z has no mods/Aerosine folder. & goto fail)
  findstr /x /c:"licenses/Kerosene-LICENSE.txt" "%~dp0dist\zip-list.txt" >nul || (echo %%~Z has no licenses/Kerosene-LICENSE.txt. & goto fail)
)
del /q "%~dp0dist\zip-list.txt" 2>nul
echo Checked: both zips have mods\Aerosine.asi, mods\Aerosine\ and Kerosene's licence, and no kit-remap.tsv.
type "%SUMS%"

echo.
echo Made dist\%NAME%.zip, dist\%LNAME%.zip and %SUMS%
if defined AEROSINE_SIGNED echo Their Aerosine.asi is signed. Attach all three to the release.
if not defined AEROSINE_SIGNED echo For testing: their Aerosine.asi isn't signed. The release script signs it (see Signing in docs\DEVELOPING.md).
goto done

:fail
echo.
echo Release stopped.
set "FAILED=1"

:done
if defined PAUSE_AT_END (
  echo.
  pause
)
if defined FAILED exit /b 1
exit /b 0
