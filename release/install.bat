@echo off
rem =================================================================================================
rem  Aerosine {VERSION} - installer
rem
rem  Extract the zip, then double-click this file. It finds your emulator's folder, copies Aerosine in,
rem  and leaves exactly one copy of Aerosine and one of ViceHook there, so nothing runs twice.
rem
rem  What it does, and nothing else:
rem   - works only in this folder and your emulator's folder: no admin rights, no internet, no registry;
rem   - copies Aerosine.asi, ViceHook.dll and the Aerosine folder (from the larp zip also
rem     bin\xinput1_4.dll, the small loader that starts ViceHook under larp; under Vodka it goes
rem     beside vodka.exe instead, which has no bin folder; MiniXS needs no loader: it loads
rem     %LOCALAPPDATA%\larp\mods itself);
rem   - moves second copies of Aerosine or ViceHook out of the mods folder (an older Aerosine.asi kept
rem     under another name, ViceVI.asi, "ViceHook - Copy.dll", ...);
rem   - saves everything it replaces or moves in an Aerosine-backup folder next to the mods folder
rem     (the last 3 installs are kept), so you can put anything back;
rem   - larp zip: puts sdl3\SDL3.dll (SDL 3) into larp's bin folder (beside vodka.exe for Vodka) only where it's
rem     needed: plain larp, which reads PlayStation and Switch pads only through it, or a pad connected that the layer
rem     can't read itself; a layer that reads PlayStation pads itself works without it (with it, their adaptive
rem     triggers and light bar stay off), so Aerosine's copy from an earlier install is taken out there (to the
rem     backup); a layer's own SDL3.dll is never touched;
rem   - keeps your settings, bookmarks and saved outfits (they aren't in the zip);
rem   - remembers your larp folder in %LOCALAPPDATA%\Aerosine\installer-larp-folder.txt (Vodka's in
rem     installer-vodka-folder.txt) for next time.
rem   - writes the version into the Aerosine folder (Aerosine\version.txt) and notes each folder it installs
rem     into in %LOCALAPPDATA%\Aerosine\installs.txt, so update.bat finds every copy later.
rem  Rather do it by hand? INSTALL.txt has the steps. To update later, run update.bat (in this zip, and in the
rem  Aerosine folder of every install): it downloads the newest release and runs its install.bat for each copy.
rem
rem  Double-clicked, it asks first: [1] find the game by itself, or [2] paste the folder you start the
rem  game from (it then works out where that emulator loads mods from).
rem
rem  Options (double-clicking needs none; any of them skips that first question):
rem    install.bat victory, darner or both     which emulator (foxhound and Ocean Drive use VIctory's folder)
rem    install.bat "D:\Games\larp"              which larp folder (larp zip)
rem    install.bat "D:\Games\Nerr-Windows-x64"  Nerr's folder works too: Aerosine goes into its runtime folder
rem                                             (not Nerr 7: it only starts Kerosene)
rem    install.bat "D:\Games\vodka"             Vodka's folder works too (the one with vodka.exe; larp zip),
rem                                             and vodka-rdna's (the same layout)
rem    install.bat "D:\src\bandaid"             bandaid (a larp fork built from source): its folder, or
rem                                             target\release with bandaid.exe (larp zip)
rem    install.bat "D:\SHADDER-v10.0"          SHADDER (a larp fork): its folder, with Shadder.exe (larp zip).
rem    install.bat "D:\larp-more-better"       larp-more-better: its folder (with larp-launcher.exe; larp zip).
rem                                             Aerosine goes in its mods folder, which it loads itself: no loader
rem                                             Aerosine goes in engine\mods, which SHADDER loads itself: no loader
rem    install.bat minixs                       MiniXS (a fork of larp): %LOCALAPPDATA%\larp\mods (either zip)
rem    install.bat coroq                        Coroq: %LOCALAPPDATA%\Coroq\aerosine, switched on in its settings (either zip)
rem    install.bat "D:\DarlingLucia"            DarlingLucia: its Mods folder, switched on in its settings (either zip)
rem    install.bat suspect                      Suspect: the mods folder of its data folder (either zip)
rem    install.bat leila                        Leila: %LOCALAPPDATA%\Leila\mods (either zip)
rem    install.bat clancy                       clancy-larp; also mandy, vcrr, kestrel and revive: %LOCALAPPDATA%\<theirs>\mods
rem                                             (either zip, :own_row)
rem    install.bat "C:\Games\GTA6"              VIctory / darner zip: the folder you start the game from (with
rem                                             darner.exe, victory.exe, foxhound.exe or OceanDrive.exe), darner's
rem                                             source / script folder, or a mods folder
rem    install.bat "D:\Games\its folder"        any other launcher (larp zip): a folder with a program that runs the Xbox
rem                                             version and loads xinput1_4.dll, which is checked first (:is_other)
rem    /y          don't ask; install into what it finds (stops if that isn't clear)
rem    /nopause    don't wait for a key at the end
rem  For update.bat (they change nothing and print one line per copy:
rem  AEROSINE-INSTALL|<layer>|<zip: vd, larp or any>|<what to pass to install.bat>|<mods folder>|<version>):
rem    /list              every copy of Aerosine on this PC: found the way [1] finds the layers, plus the folders
rem                       in installs.txt; only mods folders with Aerosine.asi in them
rem    /which "<folder>"  the one copy a folder (or victory, darner, minixs) means; version - when Aerosine isn't there yet
rem =================================================================================================
rem  Paths reach a CALL as "%%NAME%%" (or through a variable, for a FOR variable or %%1), never as "%NAME%": CALL
rem  doubles every ^ in the text it is given, but expands %%NAME%% only after that, so a folder with a ^ in its name
rem  (C:\Games^1, pasted, dragged in or found) works as any other.
setlocal EnableExtensions DisableDelayedExpansion
set "VER={VERSION}"
if "%VER:~0,1%"=="{" set "VER=dev"
title Aerosine %VER% installer

set "SRC=%~dp0"
set "SRC=%SRC:~0,-1%"
set "YES="
set "NO_PAUSE="
set "WANT="
set "RC=0"
set "NOTE_SRC="
set "VODKA_DIR="
set "LARP="
set "LIST_MODE="
set "REC="
set "FIRST_T="
set "ANYC="
set "MORE="
set /a NDONE=0, NMOVED=0, NC=0, NSH=0
rem Coroq's own folders (0.15.0): one pair for every copy of it, unless COROQ_PROFILE_DIR moves them.
set "CQL=%LOCALAPPDATA%\Coroq"
set "CQR=%APPDATA%\Coroq"
if defined COROQ_PROFILE_DIR set "CQL=%COROQ_PROFILE_DIR:"=%\Local\Coroq"
if defined COROQ_PROFILE_DIR set "CQR=%COROQ_PROFILE_DIR:"=%\Roaming\Coroq"
if defined COROQ_PROFILE_DIR for %%I in ("%CQL%") do set "CQL=%%~fI"
if defined COROQ_PROFILE_DIR for %%I in ("%CQR%") do set "CQR=%%~fI"
rem Aerosine's folder there: ours, or the one of a ViceHook.dll that Coroq starts already (only one ViceHook can run).
set "CQK=%CQL%\aerosine"
set "KS_CSET=%CQR%\settings"
if exist "%KS_CSET%" findstr /i /l "ViceHook.dll" "%KS_CSET%" >nul 2>&1 && call :coroq_place
rem Suspect's and Leila's mods folders (0.15.5).
call :suspect_home
set "LEM=%LOCALAPPDATA%\Leila\mods"

:args
if "%~1"=="" goto args_done
if /i "%~1"=="/y" set "YES=1" & shift & goto args
if /i "%~1"=="-y" set "YES=1" & shift & goto args
if /i "%~1"=="/nopause" set "NO_PAUSE=1" & shift & goto args
if /i "%~1"=="-nopause" set "NO_PAUSE=1" & shift & goto args
if /i "%~1"=="/list" set "LIST_MODE=list" & shift & goto args
if /i "%~1"=="/which" set "LIST_MODE=which" & shift & goto args
set "WANT=%~1"
shift
goto args
:args_done
if defined LIST_MODE goto list

echo.
echo  Aerosine %VER% installer
echo  =========================
echo.

rem The copy of this file in the Aerosine folder (Aerosine\updater) is update.bat's, to find Aerosine's copies.
for %%I in ("%SRC%") do if /i "%%~nxI"=="updater" if exist "%SRC%\..\update.bat" goto updater_copy

if not exist "%SRC%\mods\Aerosine.asi" goto no_files
if not exist "%SRC%\mods\ViceHook.dll" goto no_files
if not exist "%SRC%\mods\Aerosine\*" goto no_files

rem A name for this install's backup folder. Sortable, so only the newest 3 are kept.
set "RUN_STAMP="
for /f "delims=" %%T in ('powershell -NoProfile -NonInteractive -Command "Get-Date -Format yyyy-MM-dd_HHmmss" 2^>nul') do set "RUN_STAMP=%%T"
if not defined RUN_STAMP set "RUN_STAMP=install-%RANDOM%%RANDOM%"

rem MiniXS asked for by name (or by its mods folder, or the folder with MiniXS.exe): the same mods\ from either zip.
if defined WANT call :is_minixs "%%WANT%%" && goto minixs_given
rem Coroq and DarlingLucia (0.15.0): from either zip too.
if defined WANT call :is_coroq "%%WANT%%" && goto any_given
rem Suspect and Leila (0.15.5): the same.
if defined WANT call :is_suspect "%%WANT%%" && goto any_given
if defined WANT call :is_leila "%%WANT%%" && goto any_given
if defined WANT if not defined IS_NAMED call :is_own "%%WANT%%" && goto any_given
rem (A name is a name, whatever folder this runs from.)
set "IS_NAMED="
for %%X in (victory foxhound oceandrive darner both) do if /i "%WANT%"=="%%X" set "IS_NAMED=1"
if defined WANT if not defined IS_NAMED call :is_lucia "%%WANT%%" && goto any_given
if defined WANT if not defined IS_NAMED call :is_bogdy "%%WANT%%" && goto any_given

rem 0.15.0 (#408): the larp zip without its loader (moved, or taken by an antivirus) said it was for VIctory and darner. Only
rem the larp zip has sdl3\.
if not exist "%SRC%\bin\xinput1_4.dll" if exist "%SRC%\sdl3\*" goto no_loader

rem Double-clicked (nothing asked for on the command line): first, how to install.
set "MODE=auto"
set "SAID_FOR="
if not defined WANT if not defined YES call :start_menu
if "%MODE%"=="quit" goto cancelled

if exist "%SRC%\bin\xinput1_4.dll" goto larp


rem =================================================================================================
rem  VIctory, foxhound, Ocean Drive and darner: %LOCALAPPDATA%\victory\mods and %LOCALAPPDATA%\darner\mods
rem =================================================================================================
:vd
if not defined SAID_FOR echo  This zip is for VIctory, foxhound, Ocean Drive, darner, Coroq, DarlingLucia, Suspect, Leila, clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve.
if not defined SAID_FOR echo.
call :homes
set "DSRC="
set "DEXE="
set "DO_V="
set "DO_D="
set "OWN_MODS="
if "%MODE%"=="paste" goto vd_paste
if not defined WANT goto vd_find
if /i "%WANT%"=="victory" set "DO_V=1"
if /i "%WANT%"=="foxhound" set "DO_V=1"
if /i "%WANT%"=="oceandrive" set "DO_V=1"
if /i "%WANT%"=="darner" set "DO_D=1"
if /i "%WANT%"=="both" set "DO_V=1" & set "DO_D=1"
if defined DO_V goto vd_go
if defined DO_D goto vd_go
rem Not a name: a folder (install.bat "<folder>"), the same as pasting it.
call :vd_folder "%%WANT%%"
if "%VDF%"=="ok" goto vd_go
if "%VDF%"=="minixs" goto minixs_given
if "%VDF%"=="any" goto any_given
if "%VDF%"=="stop" set "RC=1" & goto end
echo  Options: victory, darner, both, minixs, coroq, suspect, leila, clancy, mandy, vcrr, kestrel, revive, or a folder (the one you start the game from).
set "RC=1"
goto end

rem ---- [1] Find it: the emulators' own folders in %LOCALAPPDATA% (darner's home) -----------------------------
:vd_find
echo  Looking for VIctory, foxhound, Ocean Drive and darner...
echo.
set "HAVE_V="
set "HAVE_D="
if exist "%VIC%\*" set "HAVE_V=1"
if exist "%DAR%\*" set "HAVE_D=1"
call :coroq_found
call :suspect_found
call :leila_found
call :own_found
call :lucia_found
call :lucia_scan
if %NC%==0 goto vd_find_two
rem /y keeps to VIctory's and darner's folders when they are there, as before.
if defined YES if defined HAVE_V goto vd_find_two
if defined YES if defined HAVE_D goto vd_find_two
if defined HAVE_V call :add_cand "%%VIC%%\mods"
if defined HAVE_D call :add_cand "%%DAR%%\mods"
if %NC%==1 goto larp_found_one
goto larp_choose
:vd_find_two
if defined HAVE_V if defined HAVE_D goto vd_both
if defined HAVE_V goto vd_only_v
if defined HAVE_D goto vd_only_d
goto vd_none

:vd_both
echo  Found both:
echo    [1] VIctory, foxhound or Ocean Drive:  "%VIC%\mods"
echo    [2] darner:                            "%DAR%\mods"
echo    [3] both
echo    [P] another folder (paste it)
if defined YES set "DO_V=1" & set "DO_D=1" & goto vd_go
choice /c 123PQ /n /m " Install into which? Press 1, 2, 3 or P (Q quits): "
if errorlevel 5 goto cancelled
if errorlevel 4 goto vd_paste
if errorlevel 3 set "DO_V=1" & set "DO_D=1" & goto vd_go
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

:vd_only_v
echo  Found VIctory's mods folder (foxhound and Ocean Drive load mods from it too):
echo    "%VIC%\mods"
if defined YES set "DO_V=1" & goto vd_go
choice /c YDPQ /n /m " Install there? Y = yes, D = darner instead, P = paste another folder, Q = quit: "
if errorlevel 4 goto cancelled
if errorlevel 3 goto vd_paste
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

:vd_only_d
echo  Found darner's mods folder (darner.exe loads mods from it, wherever darner.exe is):
echo    "%DAR%\mods"
if defined YES set "DO_D=1" & goto vd_go
choice /c YVPQ /n /m " Install there? Y = yes, V = VIctory / foxhound / Ocean Drive instead, P = paste another folder, Q = quit: "
if errorlevel 4 goto cancelled
if errorlevel 3 goto vd_paste
if errorlevel 2 set "DO_V=1" & goto vd_go
set "DO_D=1"
goto vd_go

:vd_none
echo  Couldn't find VIctory's or darner's folder in "%LOCALAPPDATA%" yet (an emulator makes it the
echo  first time it runs).
echo  Playing under larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, vodka-rdna, bandaid or SHADDER?
echo  Download the larp zip instead.
echo  Playing under MiniXS? Run:  install.bat minixs
echo  Playing under Coroq, DarlingLucia, Suspect or Leila? Start it once, close it, then run this again (or press P and show its folder).
if defined YES set "RC=1" & goto end
echo    [1] make VIctory's mods folder now (VIctory, foxhound, Ocean Drive)
echo    [2] make darner's mods folder now
echo    [P] paste the folder you start the game from
choice /c 12PQ /n /m " Press 1, 2 or P (Q quits): "
if errorlevel 4 goto cancelled
if errorlevel 3 goto vd_paste
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

rem ---- [2] Paste the folder ------------------------------------------------------------------------------------
:vd_paste
echo.
echo  Drag the file you start the game with onto this window, then press Enter: darner.exe,
echo  OceanDrive.exe, victory.exe, foxhound.exe, Coroq.exe, DarlingLucia Launcher.exe, Suspect-Launcher.exe or
echo  leila.exe. Or paste the folder it is in:
echo.
echo    darner                          the folder with darner.exe in it
echo                                    for example: C:\Games\GTA6
echo    VIctory, foxhound, Ocean Drive  the folder with victory.exe, foxhound.exe or OceanDrive.exe in it
echo    a mods folder                   if you know which one your emulator loads, for example:
echo                                    %DAR%\mods
echo.
echo  How: open the folder in File Explorer, click the address bar at the top (it shows the folder's
echo  path), press Ctrl+C, then click in this window, press Ctrl+V (or right-click) and press Enter.
echo  Nothing is changed until you press Enter. An empty line quits.
echo.
set "P="
set /p "P= File or folder: "
if not defined P goto cancelled
set "P=%P:"=%"
if defined P for /f "tokens=* delims= " %%A in ("%P%") do set "P=%%A"
if not defined P goto cancelled
echo.
call :is_coroq "%%P%%" && goto any_given
call :is_suspect "%%P%%" && goto any_given
call :is_leila "%%P%%" && goto any_given
call :is_own "%%P%%" && goto any_given
call :is_minixs "%%P%%" && goto minixs_given
call :vd_folder "%%P%%"
if "%VDF%"=="ok" goto vd_go
if "%VDF%"=="minixs" goto minixs_given
if "%VDF%"=="any" goto any_given
if "%VDF%"=="stop" set "RC=1" & goto end
goto vd_paste

:vd_go
call :wait_closed victory.exe foxhound.exe OceanDrive.exe darner.exe
if "%RC%"=="1" goto end
set "REC=VIctory / foxhound / Ocean Drive|vd|victory"
if defined DO_V call :install_mods "%%VIC%%\mods" "VIctory / foxhound / Ocean Drive" "%%VIC%%" "F7"
if "%RC%"=="1" goto finish
if defined DO_D call :install_darner
if "%RC%"=="1" goto finish
set "REC=mods folder|vd|%OWN_MODS%"
if defined OWN_MODS call :install_mods "%%OWN_MODS%%" "The mods folder you named" "%%OWN_MODS%%\.." "F7 (F6 under darner)"
goto finish

:minixs_given
call :install_minixs
goto finish

:any_given
call :install_any "%%ANYC%%"
goto finish


rem =================================================================================================
rem  larp (CNF), GIMZZY's larp build, larp-amd: the folder with bin\larp.exe
rem  Nerr: the same layout one folder down, in Nerr-Windows-x64\runtime (bin\larp.exe, mods\ beside it)
rem  Vodka (skuza's fork of larp): the folder with vodka.exe. It has no bin folder: the zip's
rem  bin\xinput1_4.dll goes beside vodka.exe, mods\ next to it (:install_vodka)
rem  LARP is the folder found, whichever of these it is; :kind says which.
rem =================================================================================================
:larp
if not defined SAID_FOR echo  This zip is for larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, Vodka Continued, Tequila, vodka-rdna, MiniXS, bandaid, SHADDER, Coroq, DarlingLucia, Suspect, Leila, clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve.
if not defined SAID_FOR echo.
if "%MODE%"=="paste" goto larp_ask
if defined WANT goto larp_given
rem Extracted into larp's or Vodka's folder, or into a folder inside it?
call :is_larp "%%SRC%%" && goto larp_here
call :is_larp "%%SRC%%\.." && goto larp_here
call :is_vodka "%%SRC%%" && goto larp_here_vodka
call :is_vodka "%%SRC%%\.." && goto larp_here_vodka
call :is_shadder "%%SRC%%" && goto larp_here_shadder
call :is_shadder "%%SRC%%\.." && goto larp_here_shadder
echo  Looking for larp, larp-more-better, Nerr, Vodka, vodka-rdna, MiniXS, bandaid, SHADDER, Coroq, DarlingLucia, Suspect, Leila, clancy-larp and more...
call :minixs_found
call :coroq_found
call :suspect_found
call :leila_found
call :own_found
call :lucia_found
call :larp_running
call :vodka_running
call :gimzzy_found
call :larp_remembered
call :vodka_remembered
call :vodka_launcher_config
call :larp_scan
echo.
if %NC%==0 goto larp_none
if %NC%==1 goto larp_found_one
goto larp_choose

:larp_given
call :file_dir WANT
call :is_larp "%%WANT%%" && goto larp_go
call :is_vodka "%%WANT%%" && goto larp_given_vodka
call :is_bandaid "%%WANT%%" && goto larp_given_bandaid
call :is_shadder "%%WANT%%" && goto larp_given_shadder
call :is_other "%%WANT%%" && goto larp_given_other
echo  "%WANT%" isn't larp's, Vodka's, bandaid's or SHADDER's folder: there's no bin\larp.exe (runtime\bin\larp.exe
echo  for Nerr), vodka.exe, target\release\bandaid.exe or Shadder.exe in it. For MiniXS, run:  install.bat minixs
echo  larp-more-better: its folder is the one with larp-launcher.exe.
set "RC=1"
goto end
:larp_given_vodka
set "LARP=%VODKA_DIR%"
goto larp_go
:larp_given_bandaid
set "LARP=%BANDAID_DIR%"
goto larp_go
:larp_given_shadder
set "LARP=%SHADDER_DIR%"
goto larp_go
:larp_given_other
set "LARP=%OTH%"
echo  "%OTHX%" isn't a launcher this installer knows by name. It runs the Xbox version and loads
echo  xinput1_4.dll, so Aerosine should start in it. Nobody has tried it as far as we know.
goto larp_go

:larp_here_vodka
set "LARP=%VODKA_DIR%"
goto larp_here
:larp_here_shadder
set "LARP=%SHADDER_DIR%"
:larp_here
call :kind "%%LARP%%"
echo  This zip was extracted into %KIND%'s folder:
goto larp_confirm

:larp_found_one
call set "LARP=%%CAND1%%"
call :kind "%%LARP%%"
echo  Found %KIND%:

:larp_confirm
echo    "%LARP%"
if defined YES goto larp_go
choice /c YNQ /n /m " Install there? Y = yes, N = another folder, Q = quit: "
if errorlevel 3 goto cancelled
if errorlevel 2 if defined DAR goto vd_paste
if errorlevel 2 goto larp_ask
goto larp_go

:larp_none
echo  Couldn't find a folder of larp, Nerr, Vodka, MiniXS, bandaid, SHADDER, Coroq, DarlingLucia, Suspect or Leila by itself.
if defined YES set "RC=1" & goto end
echo  Easiest: open your emulator's launcher or start the game, then run install.bat again and press 1
echo  (a running emulator is found by itself). Or show it where your game is:
goto larp_ask

:larp_choose
echo  Found more than one:
set /a NN=NC
if %NN% GTR 9 set /a NN=9
set /a I=0
:larp_choose_list
set /a I+=1
if %I% GTR %NN% goto larp_choose_ask
call set "P=%%CAND%I%%%"
call :kind "%%P%%"
echo    [%I%] %KIND%: "%P%"
goto larp_choose_list
:larp_choose_ask
if defined YES goto larp_too_many
set /a NMORE=NC-NN
if %NMORE% GTR 0 echo    ... and %NMORE% more ([A] installs into those too; [O] to name one)
echo    [A] all of them   [O] another folder   [Q] quit
set "KEYS=123456789"
call set "KEYS=%%KEYS:~0,%NN%%%"
choice /c %KEYS%AOQ /n /m " Install into which? "
set /a PICK=%ERRORLEVEL%
if %PICK% LSS 1 goto cancelled
set /a K_ALL=NN+1, K_OTHER=NN+2
if %PICK% GTR %K_OTHER% goto cancelled
if %PICK%==%K_OTHER% if defined DAR goto vd_paste
if %PICK%==%K_OTHER% goto larp_ask
if %PICK%==%K_ALL% goto larp_all
call set "LARP=%%CAND%PICK%%%"
goto larp_go

:larp_too_many
echo  Name the one to use:  install.bat /y "D:\path\to\its folder"   (or: coroq, suspect, leila, clancy, mandy, vcrr, kestrel, revive, victory, darner, minixs)
set "RC=1"
goto end

:larp_ask
echo.
echo  Drag the file you start the game with onto this window, then press Enter: its launcher
echo  (vodka-launcher.exe, larp-launcher.exe, Nerr.exe, Shadder.exe, Coroq.exe), larp.exe or vodka.exe, or
echo  series-x.cmd / play.cmd. Or paste the folder it is in:
echo.
echo    larp, GIMZZY's build, larp-amd,  the folder with a "bin" folder and series-x.cmd
echo    larp-more-better                 (larp-launcher.exe in larp-more-better)
echo                                     (play.cmd in GIMZZY's build)
echo    Nerr                             its folder (with Nerr.exe or Nerr Launcher.exe)
echo    Vodka                            the folder with vodka.exe and vodka-launcher.exe
echo    MiniXS                           the folder with MiniXS.exe, or just type: minixs
echo    bandaid                          its folder (the one with series-x.cmd and target)
echo    SHADDER                          the folder with Shadder.exe (and its engine folder)
echo    Coroq                            the folder with Coroq.exe, or just type: coroq
echo    DarlingLucia                     the folder with DarlingLucia Launcher.exe
echo    Suspect, Leila                   just type: suspect   or: leila
echo    clancy-larp, Mandy, vcrr,        just type: clancy   mandy   vcrr   kestrel   revive
echo    Kestrel Next, ReVIve
echo.
echo  How: open the folder in File Explorer, click the address bar at the top (it shows the folder's
echo  path), press Ctrl+C, then click in this window, press Ctrl+V (or right-click) and press Enter.
echo  Nothing is changed until you press Enter. An empty line quits.
echo.
set "P="
set /p "P= File or folder: "
if not defined P goto cancelled
set "P=%P:"=%"
if defined P for /f "tokens=* delims= " %%A in ("%P%") do set "P=%%A"
if not defined P goto cancelled
echo.
call :is_minixs "%%P%%" && goto minixs_given
call :is_coroq "%%P%%" && goto any_given
call :is_suspect "%%P%%" && goto any_given
call :is_leila "%%P%%" && goto any_given
call :is_own "%%P%%" && goto any_given
call :is_lucia "%%P%%" && goto any_given
call :is_bogdy "%%P%%" && goto any_given
rem A file dragged in (a launcher, larp.exe, vodka.exe, series-x.cmd, play.cmd): the folder it is in.
call :file_dir P
call :is_larp "%%P%%" && goto larp_go
call :is_vodka "%%P%%" && goto larp_given_vodka
call :is_bandaid "%%P%%" && goto larp_given_bandaid
call :is_shadder "%%P%%" && goto larp_given_shadder
rem A darner or VIctory folder: the other zip.
set "OTHER_ZIP="
if exist "%P%\darner*.exe" set "OTHER_ZIP=1"
for %%X in (victory foxhound oceandrive) do if exist "%P%\%%X*.exe" set "OTHER_ZIP=1"
if defined OTHER_ZIP echo  That's darner's, VIctory's, foxhound's or Ocean Drive's folder. Those need the other download,
if defined OTHER_ZIP echo  Aerosine-%VER%-victory-darner.zip: extract it and run its install.bat.
if defined OTHER_ZIP set "RC=1" & goto end
call :is_other "%%P%%" && goto larp_given_other
echo  There's no bin\larp.exe (runtime\bin\larp.exe for Nerr), vodka.exe, MiniXS.exe,
echo  target\release\bandaid.exe or Shadder.exe in "%P%",
echo  and it isn't larp-more-better's folder (the one with larp-launcher.exe).
echo  Paste the folder you start the game from.
echo.
goto larp_ask

:larp_all
set /a J=0
:larp_all_next
set /a J+=1
if %J% GTR %NC% goto finish
call set "LARP=%%CAND%J%%%"
call :deps_folder "%%LARP%%"
call :install_any "%%LARP%%"
if "%RC%"=="1" goto finish
goto larp_all_next

:larp_go
call :deps_folder "%%LARP%%"
call :install_any "%%LARP%%"
goto finish

rem ---- A Vodka built from source (older Americas Launchers did that): target\release\deps is the compiler's folder, with a
rem      copy of the program that is never played (#359). The one played is a folder up. -------------------------------
:deps_folder
set "DF=%~f1"
if /i not "%DF:~-20%"=="\target\release\deps" exit /b 0
for %%I in ("%DF%\..") do set "DF=%%~fI"
call :is_vodka "%%DF%%" || exit /b 0
set "LARP=%VODKA_DIR%"
echo  That folder is the compiler's own; the game is played from the one above it:
echo    "%LARP%"
exit /b 0


rem =================================================================================================
rem  The end
rem =================================================================================================
:finish
echo.
if "%RC%"=="1" goto finish_failed
if %NDONE%==0 goto finish_nothing
echo  Done: Aerosine %VER% is installed.
if %NMOVED% GTR 0 echo  Extra copies moved out so nothing runs twice: %NMOVED% (they're in the Aerosine-backup folder).
if defined NOTE_SRC echo  You extracted the zip into the mods folder. Nothing loads from it there: you can delete "%SRC%" now.
if defined MORE goto finish_more
echo  Start the game: a message says "Aerosine ... ready". Controls and help: INSTALL.txt, https://github.com/Aseoriy/Aerosine
if defined FIRST_T if exist "%FIRST_T%\Aerosine\update.bat" echo  To update later, run update.bat: "%FIRST_T%\Aerosine\update.bat"
goto end

:finish_more
if defined AEROSINE_MORE_FILE > "%AEROSINE_MORE_FILE%" echo 1
echo.
echo  Not finished yet: do what it says above at ONE MORE STEP. Until then Aerosine doesn't start there.
goto end

:finish_nothing
echo  Nothing was installed.
goto end

:finish_failed
echo  The install stopped. Files changed so far were saved in the Aerosine-backup folder named above.
echo  INSTALL.txt shows how to install by hand. Help: https://github.com/Aseoriy/Aerosine/issues
goto end

:no_files
echo  The Aerosine files aren't next to install.bat.
echo  Extract the whole zip first (right-click it, Extract All...), then run install.bat from the
echo  extracted folder. Running it from inside the zip doesn't work.
set "RC=1"
goto end

:no_loader
echo  This zip is for larp (CNF), Vodka and the other larp builds, but a file is missing from it:
echo    bin\xinput1_4.dll   (it starts Aerosine with the game)
echo.
echo  Nothing was installed. The file may have been moved, or removed by your antivirus (in Windows Security, look under
echo  Virus and threat protection, Protection history). Extract the whole zip again, look if the file is in the bin
echo  folder, then run install.bat from there.
echo  Only trust a zip from github.com/Aseoriy/Aerosine.
set "RC=1"
goto end

:cancelled
echo.
echo  Cancelled. Nothing was changed.
goto end

:updater_copy
echo  This copy of install.bat is the one update.bat uses to find Aerosine on this PC.
echo  To update Aerosine, run update.bat in the Aerosine folder (one folder up). To install, run
echo  install.bat from the extracted zip.
set "RC=1"
goto end

:end
if not defined NO_PAUSE echo.
if not defined NO_PAUSE pause
endlocal & exit /b %RC%


rem =================================================================================================
rem  For update.bat: /list (every copy of Aerosine on this PC) and /which "<folder>" (the copy a folder means).
rem  Nothing is changed. One line per copy, from :list_print. The layers are found as [1] finds them.
rem =================================================================================================
:list
call :homes
set /a NL=0
if /i "%LIST_MODE%"=="which" goto which
call :minixs_found
call :coroq_found
call :suspect_found
call :leila_found
call :own_found
call :lucia_found
call :larp_running
call :vodka_running
call :gimzzy_found
call :larp_remembered
call :vodka_remembered
call :vodka_launcher_config
call :larp_scan
call :list_add "VIctory / foxhound / Ocean Drive" vd victory "%%VIC%%\mods"
call :list_add darner vd darner "%%DAR%%\mods"
set /a I=0
:list_cands
set /a I+=1
if %I% GTR %NC% goto list_print
call set "P=%%CAND%I%%%"
call :kind "%%P%%"
if "%KIND%"=="MiniXS" call :list_add MiniXS any minixs "%%P%%" & goto list_cands
if "%KIND%"=="SHADDER" call :list_add SHADDER larp "%%P%%" "%%P%%\engine\mods" & goto list_cands
if "%KIND%"=="Nerr 7" call :list_add "Nerr 7" larp "%%P%%" "%%P%%\kerosene" & goto list_cands
if "%KIND%"=="VIctory Bogdy" call :list_add "VIctory Bogdy" any "%%P%%" "%%P%%\mods" & goto list_cands
if "%KIND%"=="Coroq" call :list_add Coroq any coroq "%%CQK%%" & goto list_cands
if "%KIND%"=="Suspect" call :list_add Suspect any suspect "%%SUH%%\mods" & goto list_cands
if "%KIND%"=="Leila" call :list_add Leila any leila "%%LEM%%" & goto list_cands
if defined OW call :list_add "%%ON%%" any "%%OW%%" "%%ANYC%%" & goto list_cands
if "%KIND%"=="DarlingLucia" call :lucia_paths "%%P%%"
if "%KIND%"=="DarlingLucia" if defined LBAD goto list_cands
if "%KIND%"=="DarlingLucia" call :list_add DarlingLucia any "%%P%%" "%%L_MODS%%" & goto list_cands
call :list_add "%%KIND%%" larp "%%P%%" "%%P%%\mods"
goto list_cands

:which
set "KS_WHICH=1"
if not defined WANT set "RC=1" & goto list_end
set "W=%WANT%"
if "%W:~-1%"=="\" set "W=%W:~0,-1%"
rem The names install.bat takes work here too.
for %%X in (victory foxhound oceandrive) do if /i "%W%"=="%%X" call :list_add "VIctory / foxhound / Ocean Drive" vd victory "%%VIC%%\mods" & goto list_print
if /i "%W%"=="darner" call :list_add darner vd darner "%%DAR%%\mods" & goto list_print
call :is_minixs "%%W%%" && call :list_add MiniXS any minixs "%%LOCALAPPDATA%%\larp\mods" && goto list_print
call :is_coroq "%%W%%" && call :list_add Coroq any coroq "%%CQK%%" && goto list_print
call :is_suspect "%%W%%" && if defined SU_BAD (set "RC=1" & goto list_end) else call :list_add Suspect any suspect "%%SUH%%\mods" && goto list_print
call :is_leila "%%W%%" && call :list_add Leila any leila "%%LEM%%" && goto list_print
call :is_own "%%W%%" && call :list_add "%%ON%%" any "%%OW%%" "%%ANYC%%" && goto list_print
call :is_lucia "%%W%%" && call :lucia_paths "%%ANYC%%" && if defined LBAD (set "RC=1" & goto list_end) else call :list_add DarlingLucia any "%%ANYC%%" "%%L_MODS%%" && goto list_print
call :is_bogdy "%%W%%" && call :list_add "VIctory Bogdy" any "%%ANYC%%" "%%ANYC%%\mods" && goto list_print
rem A layer's mods folder named: the layer's folder (larp, Nerr's runtime, Vodka, bandaid).
set "WP="
for %%I in ("%W%") do if /i "%%~nxI"=="mods" set "WP=%%~dpI"
for %%I in ("%W%") do if /i "%%~nxI"=="kerosene" if exist "%%~dpIbin\hustler_game.dll" if exist "%%~dpI..\Nerr.exe" set "WP=%%~dpI"
if defined WP set "WP=%WP:~0,-1%"
if defined WP call :which_layer "%%WP%%" && goto list_print
if defined WP call :is_shadder "%%WP%%\.." && call :which_shadder && goto list_print
call :which_layer "%%W%%" && goto list_print
set "DO_V="
set "DO_D="
set "OWN_MODS="
call :vd_folder "%%W%%" >nul
if not "%VDF%"=="ok" set "RC=1" & goto list_end
if defined DO_V call :list_add "VIctory / foxhound / Ocean Drive" vd victory "%%VIC%%\mods"
if defined DO_D call :list_add darner vd darner "%%DAR%%\mods"
if defined OWN_MODS call :list_add "mods folder" vd "%%OWN_MODS%%" "%%OWN_MODS%%"
goto list_print

:which_layer
set "KS_WL=%~1"
call :is_larp "%%KS_WL%%" && goto which_larp
call :is_vodka "%%KS_WL%%" && goto which_vodka
call :is_bandaid "%%KS_WL%%" && goto which_bandaid
call :is_shadder "%%KS_WL%%" && goto which_shadder
exit /b 1
:which_larp
call :kind "%%LARP%%"
if "%KIND%"=="Nerr 7" call :list_add "Nerr 7" larp "%%LARP%%" "%%LARP%%\kerosene" & exit /b 0
call :list_add "%%KIND%%" larp "%%LARP%%" "%%LARP%%\mods"
exit /b 0
:which_vodka
call :kind "%%VODKA_DIR%%"
call :list_add "%%KIND%%" larp "%%VODKA_DIR%%" "%%VODKA_DIR%%\mods"
exit /b 0
:which_bandaid
call :kind "%%BANDAID_DIR%%"
call :list_add "%%KIND%%" larp "%%BANDAID_DIR%%" "%%BANDAID_DIR%%\mods"
exit /b 0
:which_shadder
call :list_add SHADDER larp "%%SHADDER_DIR%%" "%%SHADDER_DIR%%\engine\mods"
exit /b 0

:list_add
set /a NL+=1
set "KSL%NL%=%~1|%~2|%~3|%~4"
exit /b 0

:list_print
powershell -NoProfile -NonInteractive -Command "$ErrorActionPreference='SilentlyContinue'; function KV($a) { $t=[Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($a)); $m=[regex]::Match($t,'AEROSINE-VERSION:([0-9A-Za-z.+-]+):'); if ($m.Success) { return $m.Groups[1].Value }; $m=[regex]::Match($t,'\x00v(\d+\.\d+\.\d+(?:-[A-Za-z]+\d*)?)\x00'); if ($m.Success) { return $m.Groups[1].Value }; $v=Join-Path (Split-Path -Parent $a) 'Aerosine\version.txt'; if (Test-Path -LiteralPath $v) { $x=Get-Content -LiteralPath $v -TotalCount 1; if ($x) { return ([string]$x).Trim() } }; '?' }; $rows=New-Object Collections.Generic.List[string]; foreach ($e in (Get-ChildItem env: | Where-Object { $_.Name -match '^KSL\d+$' } | Sort-Object { [int]$_.Name.Substring(3) })) { $rows.Add([string]$e.Value) }; $f=Join-Path $env:LOCALAPPDATA 'Aerosine\installs.txt'; if (-not $env:KS_WHICH -and (Test-Path -LiteralPath $f)) { foreach ($l in [IO.File]::ReadAllLines($f)) { $rows.Add($l) } }; $seen=@{}; foreach ($r in $rows) { $p=$r.Split('|'); if ($p.Count -ne 4 -or -not $p[3].Trim()) { continue }; $m=[IO.Path]::GetFullPath($p[3].Trim()).TrimEnd('\'); $k=$m.ToLowerInvariant(); if ($seen.ContainsKey($k)) { continue }; $seen[$k]=1; $a=Join-Path $m 'Aerosine.asi'; $v='-'; if (Test-Path -LiteralPath $a -PathType Leaf) { $v=KV $a } elseif ($p[0] -eq 'SHADDER' -and (Test-Path -LiteralPath (Join-Path $m 'Aerosine\version.txt'))) { $v='?' } elseif (-not $env:KS_WHICH) { continue }; 'AEROSINE-INSTALL|'+$p[0]+'|'+$p[1]+'|'+$p[2]+'|'+$m+'|'+$v }" 2>nul
:list_end
endlocal & exit /b %RC%


rem =================================================================================================
rem  Subroutines
rem =================================================================================================

rem ---- The emulators' homes. VIC: VIctory's (foxhound and Ocean Drive use it too). DAR: darner's mods folder is in
rem      %LOCALAPPDATA%\darner, wherever darner.exe is and whatever home is picked (read in v2026.12.24.04). D_HOME: its
rem      home, with darner-settings.txt: that folder, or the DARNER FOLDER picked in darner's F1 menu (DARNER_HOME= in
rem      %LOCALAPPDATA%\darner\folders.txt), or DARNER_HOME set in Windows, which wins. Until 0.15.0 Aerosine went into
rem      D_HOME's mods, which darner no longer reads: :darner_old takes that copy out. ----------------------------------
:homes
set "VIC=%LOCALAPPDATA%\victory"
set "DAR=%LOCALAPPDATA%\darner"
set "D_PICK="
if exist "%LOCALAPPDATA%\darner\folders.txt" for /f "usebackq tokens=1,* delims==" %%A in ("%LOCALAPPDATA%\darner\folders.txt") do if /i "%%A"=="DARNER_HOME" set "D_PICK=%%B"
set "D_HOME=%DAR%"
if defined D_PICK set "D_HOME=%D_PICK:"=%"
if defined DARNER_HOME set "D_HOME=%DARNER_HOME:"=%"
if "%D_HOME:~-1%"=="\" set "D_HOME=%D_HOME:~0,-1%"
exit /b 0

rem ---- darner, into %LOCALAPPDATA%\darner\mods. It reads three mods folders, and a file name it has already loaded is
rem      skipped: the folder above darner.exe's, darner.exe's own (DEXE, when it was given), then this one. So an Aerosine in
rem      one of the first two is the one that runs: it is updated where it is, with its settings and addons. The same for one
rem      in a picked home (D_HOME), which only v2026.12.08.01 and older read. Nothing is moved: the update.bat that
rem      runs this may be in one of them. -------------------------------------------------------------------------------
:install_darner
if /i "%D_HOME%"=="%DAR%" goto id_main
if exist "%DAR%\mods\Aerosine\*" goto id_main
if not exist "%D_HOME%\mods\Aerosine\*" goto id_main
xcopy /e /i /q /y "%D_HOME%\mods\Aerosine" "%DAR%\mods\Aerosine" >nul 2>&1 || goto id_half
if exist "%D_HOME%\mods\ViceHook.ini" if not exist "%DAR%\mods\ViceHook.ini" copy /y "%D_HOME%\mods\ViceHook.ini" "%DAR%\mods\ViceHook.ini" >nul 2>&1
echo.
echo  Your settings from "%D_HOME%\mods" are copied: darner reads mods from "%DAR%\mods" now.
goto id_main
:id_half
rd /s /q "%DAR%\mods\Aerosine" 2>nul
goto im_copy_failed
:id_main
set "REC=darner|vd|darner"
call :install_mods "%%DAR%%\mods" "darner" "%%DAR%%" "F6 (darner keeps F7 for itself)"
if "%RC%"=="1" exit /b 1
call :darner_mods "%%D_HOME%%" "%%DAR%%\Aerosine-backup\%%RUN_STAMP%%"
if defined DSRC call :darner_mods "%%DSRC%%" "%%DAR%%\Aerosine-backup\%%RUN_STAMP%%\script-folder"
if defined DEXE for %%I in ("%DEXE%\..") do set "KS_F=%%~fI\mods" & call :darner_other "%%KS_F%%" "%%DEXE%%" "darner loads this one first"
if defined DEXE set "KS_F=%DEXE%\mods" & call :darner_other "%%KS_F%%" "%%DEXE%%" "darner loads this one first"
if /i not "%D_HOME%"=="%DAR%" set "KS_F=%D_HOME%\mods" & call :darner_other "%%KS_F%%" "%%D_HOME%%" "only older versions of darner read it"
if "%RC%"=="1" exit /b 1
exit /b 0
:darner_other
if "%RC%"=="1" exit /b 1
if /i "%~1"=="%DAR%\mods" exit /b 0
if /i "%~1"=="%SRC%\mods" exit /b 0
if not exist "%~1\Aerosine.asi" exit /b 0
set "REC=darner|vd|%~f2"
rem Another emulator's too (its program is beside darner.exe)? Its own note in installs.txt stays.
for %%X in (vodka.exe vodka-continued.exe tequila.exe victory-amd.exe) do if exist "%~1\..\%%X" set "REC="
call :install_mods "%%~1" "darner, the copy that was there (%%~3)" "%%~1\.." ""
exit /b

rem ---- Note a folder just installed into in %LOCALAPPDATA%\Aerosine\installs.txt (REC: layer|zip|what to pass to
rem      install.bat; %1 the mods folder), one line per mods folder, for update.bat ------------------------------------
:remember
set "KS_REC=%REC%|%~f1"
powershell -NoProfile -NonInteractive -Command "try { $d=Join-Path $env:LOCALAPPDATA 'Aerosine'; $f=Join-Path $d 'installs.txt'; New-Item -ItemType Directory -Force -Path $d | Out-Null; $new=$env:KS_REC; $m=$new.Split('|')[3]; $keep=@(); if (Test-Path -LiteralPath $f) { $keep=@([IO.File]::ReadAllLines($f) | Where-Object { $_.Trim() -and ($_.Split('|').Count -eq 4) -and ($_.Split('|')[3] -ne $m) }) }; [IO.File]::WriteAllLines($f, [string[]]($keep + $new)) } catch {}" >nul 2>&1
set "KS_REC="
exit /b 0

rem ---- Install into one mods folder ---------------------------------------------------------------
rem %1 the mods folder   %2 what it's for   %3 the folder Aerosine-backup goes in   %4 the menu key, or ""
:install_mods
set "T=%~f1"
set "BK_ROOT=%~f3\Aerosine-backup"
set "BK=%BK_ROOT%\%RUN_STAMP%"
echo.
echo  %~2:
echo    "%T%"
set "SAME="
if /i "%T%"=="%SRC%\mods" set "SAME=1"
if not exist "%T%\*" mkdir "%T%" 2>nul
if not exist "%T%\*" goto im_cant_make
call :in_use "%%T%%\ViceHook.dll" && goto im_in_use
call :in_use "%%T%%\Aerosine.asi" && goto im_in_use
rem Second copies of Aerosine: any other .asi with Aerosine's code in it. ViceHook loads every .asi in
rem this folder, so each one would run Aerosine again.
for %%F in ("%T%\*.asi") do set "KS_F=%%~fF" & call :check_asi "%%KS_F%%"
if "%RC%"=="1" exit /b 1
rem Second copies of ViceHook: the emulator loads every .dll here, and each ViceHook loads the plugins again.
for %%F in ("%T%\*.dll") do set "KS_F=%%~fF" & call :check_dll "%%KS_F%%"
if "%RC%"=="1" exit /b 1
rem The zip's mods folder copied into the mods folder (mods\mods): nothing in it loads, but it's a second copy.
if exist "%T%\mods\Aerosine.asi" if /i not "%T%\mods"=="%SRC%\mods" call :to_backup "%%T%%\mods" "a second copy in mods\mods"
if "%RC%"=="1" exit /b 1
for /d %%D in ("%T%\Aerosine-*") do set "KS_F=%%~fD" & call :stray_zip "%%KS_F%%"
if defined SAME goto im_check
rem Save what gets replaced, then copy.
call :save_file "%%T%%\Aerosine.asi" "%%SRC%%\mods\Aerosine.asi"
if "%RC%"=="1" exit /b 1
call :save_file "%%T%%\ViceHook.dll" "%%SRC%%\mods\ViceHook.dll"
if "%RC%"=="1" exit /b 1
if exist "%T%\Aerosine\*" call :save_dir "%%T%%\Aerosine"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\mods\Aerosine.asi" "%T%\Aerosine.asi" >nul 2>&1 || goto im_copy_failed
copy /y "%SRC%\mods\ViceHook.dll" "%T%\ViceHook.dll" >nul 2>&1 || goto im_copy_failed
xcopy /e /i /q /y "%SRC%\mods\Aerosine" "%T%\Aerosine" >nul 2>&1 || goto im_copy_failed
:im_check
fc /b "%SRC%\mods\Aerosine.asi" "%T%\Aerosine.asi" >nul 2>&1 || goto im_copy_failed
fc /b "%SRC%\mods\ViceHook.dll" "%T%\ViceHook.dll" >nul 2>&1 || goto im_copy_failed
if not exist "%T%\Aerosine\banner.png" goto im_copy_failed
echo    Installed: Aerosine.asi, ViceHook.dll and the Aerosine folder.
if exist "%BK%\*" echo    Old files saved in "%BK%"
if not "%~4"=="" echo    In game, open the menu with %~4.
rem The version, for update.bat and for you; and this folder in installs.txt, so update.bat finds it again.
> "%T%\Aerosine\version.txt" echo %VER%
if defined REC call :remember "%%T%%"
if not defined FIRST_T set "FIRST_T=%T%"
set /a NDONE+=1
call :prune
exit /b 0

:im_cant_make
echo    Couldn't make this folder. Is the path right, and can you write there?
set "RC=1"
exit /b 1

:im_in_use
echo    Aerosine or ViceHook here is in use (or read-only). Close the game, then run install.bat again.
set "RC=1"
exit /b 1

:im_copy_failed
echo    Copying failed: is the disk full, or the game still running? Close the game and run install.bat again.
set "RC=1"
exit /b 1

rem ---- Install into one larp folder ---------------------------------------------------------------
rem %1 larp's folder (the one with bin\larp.exe)
:install_larp
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "LD=%R%\bin\xinput1_4.dll"
set "LD_SAME="
rem Nerr up to 6: R is Nerr-Windows-x64\runtime; Nerr Launcher.exe (Nerr.exe in 6) is one folder up. Nerr 7: :install_nerr7.
set "NERR="
for %%I in ("%R%\..") do set "N_ROOT=%%~fI"
if "%N_ROOT:~-1%"=="\" set "N_ROOT=%N_ROOT:~0,-1%"
if exist "%N_ROOT%\Nerr Launcher.exe" set "NERR=1"
if exist "%N_ROOT%\Nerr.exe" set "NERR=1"
set "REC=larp|larp|%R%"
if defined NERR set "REC=Nerr|larp|%R%"
if exist "%R%\bandaid*.exe" set "REC=bandaid|larp|%R%"
call :wait_closed larp.exe
if "%RC%"=="1" exit /b 1
if defined NERR call :wait_closed Nerr.exe "Nerr Launcher.exe"
if "%RC%"=="1" exit /b 1
if exist "%R%\bandaid*.exe" call :wait_closed Bandaid.exe
if "%RC%"=="1" exit /b 1
call :in_use "%%LD%%" && goto il_in_use
rem bin\xinput1_4.dll: Aerosine's loader, an older ViceHook loader, or another mod's file of that name?
if not exist "%LD%" goto il_mods
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 && set "LD_SAME=1"
if defined LD_SAME goto il_mods
if exist "%R%\mods\ViceHookLoader.log" goto il_mods
if exist "%R%\mods\ViceHook.dll" goto il_mods
echo.
echo  "%R%"
echo    bin\xinput1_4.dll is already there and it isn't ViceHook's loader (another mod's?).
echo    Aerosine needs that file. If you go on, the old one is saved in the Aerosine-backup folder.
if defined YES goto il_mods
choice /c YN /n /m "    Replace it? (Y/N) "
if errorlevel 2 goto il_skipped
:il_mods
call :install_mods "%%R%%\mods" "larp" "%%R%%" ""
if "%RC%"=="1" exit /b 1
if defined LD_SAME goto il_loader_ok
if /i "%SRC%"=="%R%" goto il_loader_ok
call :save_file "%%LD%%" "%%SRC%%\bin\xinput1_4.dll"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
:il_loader_ok
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
echo    Installed: bin\xinput1_4.dll (the loader that starts ViceHook when larp starts).
call :sdl3_into "%%R%%\bin" "bin\"
rem Aerosine or ViceHook put where nothing loads them (bin\, or larp's folder itself).
for %%F in ("%R%\bin\Aerosine.asi" "%R%\Aerosine.asi") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "an Aerosine.asi in the wrong folder"
for %%F in ("%R%\bin\ViceHook.dll" "%R%\ViceHook.dll") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a ViceHook.dll in the wrong folder"
if "%RC%"=="1" exit /b 1
if defined NERR call :nerr_extras
if "%RC%"=="1" exit /b 1
if not defined NERR echo    In game, open the menu with F4 (larp keeps F5 to F10: F5 is its force on-foot toggle).
if not exist "%LOCALAPPDATA%\Aerosine\*" mkdir "%LOCALAPPDATA%\Aerosine" 2>nul
> "%LOCALAPPDATA%\Aerosine\installer-larp-folder.txt" echo "%R%"
exit /b 0

:il_in_use
echo.
echo  "%R%"
echo    bin\xinput1_4.dll is in use: close larp, then run install.bat again.
set "RC=1"
exit /b 1

:il_skipped
echo    Skipped this folder; nothing was changed in it.
exit /b 0

rem ---- Double-clicked: how to install. MODE: auto ([1] find it), paste ([2] paste the folder) or quit --------
:start_menu
set "ZIP_FOR=VIctory, foxhound, Ocean Drive, darner, Coroq, DarlingLucia, Suspect, Leila, clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve"
if exist "%SRC%\bin\xinput1_4.dll" set "ZIP_FOR=larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, vodka-rdna, MiniXS, bandaid, SHADDER, Coroq, DarlingLucia, Suspect, Leila, clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve"
set "SAID_FOR=1"
echo  This zip is for %ZIP_FOR%.
echo  Close the game first. Nothing is changed until you say yes.
echo.
echo  How do you want to install?
echo.
echo    [1] Find my game for me   (recommended)
echo        Looks for your emulator on this PC, shows you what it found and asks before
echo        installing.
if exist "%SRC%\bin\xinput1_4.dll" echo        Not found? Open your emulator's launcher or start the game, then run this again and
if exist "%SRC%\bin\xinput1_4.dll" echo        press 1: an emulator that is running is found by itself.
echo.
echo    [2] I'll show you where my game is
echo        Drag the file you start the game with onto this window and press Enter: its launcher,
echo        its .exe, or series-x.cmd / play.cmd. Or paste the folder it is in. Aerosine then goes
echo        where that emulator loads mods from. Use this if [1] can't find your game or finds the
echo        wrong one.
echo.
echo    [Q] Quit
echo.
choice /c 12Q /n /m " Press 1, 2 or Q: "
if errorlevel 3 set "MODE=quit" & exit /b 0
if errorlevel 2 set "MODE=paste" & exit /b 0
if errorlevel 1 set "MODE=auto" & echo.& exit /b 0
set "MODE=quit"
echo.
exit /b 0

rem ---- A folder for the VIctory / darner zip (pasted, dragged in, or install.bat "<folder>"): where Aerosine goes.
rem      VDF: ok (DO_V, DO_D or OWN_MODS set; DSRC for darner's script folder; D_HOME for a darner home named), minixs,
rem      stop (a larp-style folder: the other zip) or again (not one of ours: said why) ---------------------------
:vd_folder
set "VDF=again"
set "F=%~f1"
if "%F:~-1%"=="\" set "F=%F:~0,-1%"
if not exist "%F%" echo  "%F%" doesn't exist. Check the path (copy it from File Explorer's address bar) and try again.& exit /b 0
set "OX="
call :other_exe "%%F%%" && set "OX=1"
rem A file (darner.exe dragged in, say): its folder.
rem A folder is asked for as "X\*": newer Windows 11 says yes to "X\" for a file too.
if not exist "%F%\*" for %%I in ("%F%") do set "F=%%~dpI"
if "%F:~-1%"=="\" set "F=%F:~0,-1%"
call :is_minixs "%%F%%"
if not errorlevel 1 set "VDF=minixs" & exit /b 0
rem Before VIctory: DarlingLucia's bin has a victory.exe of its own.
call :is_coroq "%%F%%"
if not errorlevel 1 set "VDF=any" & exit /b 0
call :is_suspect "%%F%%" && set "VDF=any"
if "%VDF%"=="any" exit /b 0
call :is_leila "%%F%%" && set "VDF=any"
if "%VDF%"=="any" exit /b 0
if not defined OX call :is_own "%%F%%" && set "VDF=any"
if "%VDF%"=="any" exit /b 0
if defined OX goto vd_folder_named
call :is_lucia "%%F%%"
if not errorlevel 1 set "VDF=any" & exit /b 0
:vd_folder_named
rem darner: the folder with darner.exe, or its source / script folder.
if exist "%F%\.darner-root" set "DSRC=%F%" & set "DO_D=1"
if exist "%F%\bin\darner*.exe" set "DO_D=1" & set "DEXE=%F%\bin"
if exist "%F%\darner*.exe" set "DO_D=1" & set "DEXE=%F%"
if defined DO_D echo  darner: Aerosine goes into darner's mods folder, "%DAR%\mods" (darner.exe loads mods from there).
if defined DO_D set "VDF=ok" & exit /b 0
if not defined OX call :is_bogdy "%%F%%" && set "VDF=any"
if "%VDF%"=="any" exit /b 0
rem VIctory, foxhound, Ocean Drive: they all load mods from %LOCALAPPDATA%\victory\mods.
for %%X in (victory foxhound oceandrive) do if exist "%F%\%%X*.exe" set "DO_V=1"
if defined DO_V echo  VIctory / foxhound / Ocean Drive: Aerosine goes into "%VIC%\mods" (they load mods from there).
if defined DO_V set "VDF=ok" & exit /b 0
rem The emulators' own folders, or their mods folders.
if /i "%F%"=="%DAR%" set "DO_D=1"
if /i "%F%"=="%DAR%\mods" set "DO_D=1"
if /i "%F%"=="%D_HOME%" set "DO_D=1"
if /i "%F%"=="%D_HOME%\mods" set "DO_D=1"
if /i "%F%"=="%VIC%" set "DO_V=1"
if /i "%F%"=="%VIC%\mods" set "DO_V=1"
if defined DO_V set "VDF=ok" & exit /b 0
if defined DO_D set "VDF=ok" & exit /b 0
rem A darner home somewhere else (a DARNER FOLDER picked in darner's F1 menu): its darner-settings.txt is in it.
for %%I in ("%F%") do set "FN=%%~nxI"
for %%I in ("%F%\..") do set "FP=%%~fI"
if exist "%F%\darner-settings.txt" set "D_HOME=%F%" & set "DO_D=1" & set "VDF=ok" & exit /b 0
if /i "%FN%"=="mods" if exist "%FP%\darner-settings.txt" set "D_HOME=%FP%" & set "DO_D=1" & set "VDF=ok" & exit /b 0
rem Any other mods folder: installed there as it is.
if /i "%FN%"=="mods" set "OWN_MODS=%F%" & set "VDF=ok" & exit /b 0
call :is_larp "%%F%%" && goto vd_folder_larp
call :is_vodka "%%F%%" && goto vd_folder_larp
call :is_bandaid "%%F%%" && goto vd_folder_larp
call :is_other "%%F%%" && goto vd_folder_other
echo  "%F%" isn't a folder this zip installs into: there's no darner.exe, victory.exe, foxhound.exe
echo  or OceanDrive.exe in it, and it isn't a mods folder. Paste the folder you start the game from.
exit /b 0
:vd_folder_other
echo  "%OTHX%" isn't a launcher this installer knows by name. It loads mods the way larp does, so try the
echo  other download, Aerosine-%VER%-larp.zip: extract it and run its install.bat.
set "VDF=stop"
exit /b 0
:vd_folder_larp
echo  "%F%" is larp's, Nerr's, Vodka's or bandaid's folder. Those need the other download,
echo  Aerosine-%VER%-larp.zip: extract it and run its install.bat.
set "VDF=stop"
exit /b 0

rem ---- darner v2026.12.08.01 only: turn its mods folder on (DARNER_MODS=1 in darner-settings.txt) --------
rem darner loads its mods folder by itself, except v2026.12.08.01 (versions from v2026.12.10.01 on ignore the line; read
rem 2026-12-24). That one loads it only with DARNER_MODS=1, which it reads from
rem darner-settings.txt in its home (the folder given: %LOCALAPPDATA%\darner, or DARNER_HOME) or from --set; a Windows environment
rem variable doesn't work (darner clears its own at start). Aerosine issue #60, confirmed on v2026.12.08.01. The
rem line is added (or a DARNER_MODS line set to 1) and a DARNER_NO_MODS line (it keeps mods off in later darner
rem builds) taken out; every other line is kept as it was and the old file saved in the backup folder (%%2). A missing
rem file is made with that line and a settings version line (DARNER_MENU_SETTINGS_VERSION=3: its .before-v3 backup says 3),
rem so its one-time reset of older files doesn't take the line out again. Older darner versions ignore both lines.
:darner_mods
set "DSET=%~f1\darner-settings.txt"
set "KS_DSET=%DSET%"
set "KS_DBK=%~2"
set "DM="
for /f "delims=" %%R in ('powershell -NoProfile -NonInteractive -Command "try { $f=$env:KS_DSET; $lf=[string][char]10; $crlf=[string][char]13+$lf; $ex=Test-Path -LiteralPath $f; $t=''; if ($ex) { $t=[IO.File]::ReadAllText($f) }; $nl=$crlf; if ($t.Length -gt 0 -and -not $t.Contains($crlf)) { $nl=$lf }; $keep=New-Object Collections.Generic.List[string]; $n=0; $on=0; $nm=0; foreach ($l in $t.Replace($crlf,$lf).Split([char]10)) { $k=$l.Trim(); $e=$k.IndexOf('='); $key=''; if ($e -gt 0) { $key=$k.Substring(0,$e).Trim() }; if ($key -ieq 'DARNER_MODS') { $n++; if ($k.Substring($e+1).Trim() -eq '1') { $on++ } } elseif ($key -ieq 'DARNER_NO_MODS') { $nm++ } else { $keep.Add($l) } }; if ($n -eq 1 -and $on -eq 1 -and $nm -eq 0) { 'on'; exit }; while ($keep.Count -gt 0 -and $keep[$keep.Count-1].Trim() -eq '') { $keep.RemoveAt($keep.Count-1) }; if (-not $ex) { $keep.Add('DARNER_MENU_SETTINGS_VERSION=3') }; $keep.Add('DARNER_MODS=1'); if ($ex) { New-Item -ItemType Directory -Force -Path $env:KS_DBK | Out-Null; Copy-Item -LiteralPath $f -Destination (Join-Path $env:KS_DBK 'darner-settings.txt') -Force } else { New-Item -ItemType Directory -Force -Path (Split-Path -Parent $f) | Out-Null }; [IO.File]::WriteAllText($f, ($keep -join $nl) + $nl, (New-Object Text.UTF8Encoding($false))); if (-not $ex) { 'made' } elseif ($n -gt 0 -or $nm -gt 0) { 'set' } else { 'added' } } catch { 'fail' }" 2^>nul') do set "DM=%%R"
set "KS_DSET="
if "%DM%"=="on" exit /b 0
if "%DM%"=="added" goto dm_done
if "%DM%"=="set" goto dm_done
if "%DM%"=="made" goto dm_done
echo    Couldn't write "%DSET%". Only darner v2026.12.08.01 needs it (DARNER_MODS=1 in that file); newer
echo    versions load Aerosine without it.
exit /b 0
:dm_done
echo    Put DARNER_MODS=1 in "%DSET%", for darner v2026.12.08.01 (newer versions load mods without it).
if not "%DM%"=="made" echo    The old file is saved in "%KS_DBK%"
exit /b 0

rem ---- Nerr 7 ---------------------------------------------------------------------------------------
rem Nerr 7 (larp-nerr 7.0) loads one menu from a place of its own, runtime\kerosene, by Kerosene's file names, and runtime\mods is
rem off there. Aerosine has other names, so it would be copied in and never start: nothing is installed. %1 its runtime folder
:install_nerr7
echo.
echo  "%~f1"
echo    This is Nerr 7. It only starts Kerosene, by its file name, so Aerosine doesn't work there yet.
echo    Use Nerr 6, or another emulator from INSTALL.txt.
goto il_skipped

rem ---- Is %1 ViceHook's loader, from any release? The zip's own, or its log %2 is there, or it has ViceHook's name in it
rem      (every one has; Windows' own xinput1_4.dll and other mods' don't). errorlevel 0: yes. ----
:our_loader
if not exist "%~1" exit /b 1
fc /b "%SRC%\bin\xinput1_4.dll" "%~1" >nul 2>&1 && exit /b 0
if exist "%~2" exit /b 0
set "KS_LD=%~1"
powershell -NoProfile -NonInteractive -Command "try { if ([Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes($env:KS_LD)).Contains('ViceHook')) { exit 0 } } catch { }; exit 1" >nul 2>&1
exit /b %errorlevel%

rem ---- Nerr only: notes, and Aerosine copied by hand into Nerr's own folder (nothing loads it there) ---
:nerr_extras
if /i "%SRC%"=="%N_ROOT%" goto nerr_notes
for %%F in ("%N_ROOT%\mods\Aerosine.asi" "%N_ROOT%\mods\ViceHook.dll" "%N_ROOT%\mods\Aerosine") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a copy in Nerr's own folder, where nothing loads it,"
if "%RC%"=="1" exit /b 1
if exist "%N_ROOT%\bin\xinput1_4.dll" fc /b "%SRC%\bin\xinput1_4.dll" "%N_ROOT%\bin\xinput1_4.dll" >nul 2>&1 && call :to_backup "%%N_ROOT%%\bin\xinput1_4.dll" "a loader in Nerr's own folder, where nothing loads it,"
if "%RC%"=="1" exit /b 1
:nerr_notes
echo    Nerr: Aerosine is in its runtime folder. Start the game from Nerr Launcher as usual.
echo    In game, open the menu with F5 (Nerr keeps F1 to F4 for its panels, F7 for Menyoo, F9 for the mouse).
echo    Ghost Observer is on Home there; change keys in Aerosine's Settings, Hotkeys.
if /i "%SRC%"=="%N_ROOT%" echo    You extracted the zip into Nerr's own folder: the bin and mods folders it made there aren't used.
set "NM="
findstr /r /i /c:"^ *load_mods *= *on" /c:"^ *load_mods *= *1" /c:"^ *load_mods *= *true" "%R%\options.ini" >nul 2>&1 && set "NM=1"
for /d %%T in ("%R%\data\*") do findstr /r /i /c:"^ *load_mods *= *on" /c:"^ *load_mods *= *1" /c:"^ *load_mods *= *true" "%%~fT\settings.ini" >nul 2>&1 && set "NM=1"
if defined NM echo    Note: Nerr's own "Load local DLL and ASI mods" is on. Aerosine doesn't need it: turn it off in Nerr Launcher or F1, or Aerosine may load twice.
exit /b 0

rem ---- Is %1 larp's folder (or its bin folder, or Nerr's folder)? Sets LARP to larp's folder. -------
:is_larp
if "%~1"=="" exit /b 1
set "P=%~f1"
if "%P:~-1%"=="\" set "P=%P:~0,-1%"
if exist "%P%\bin\larp*.exe" goto is_larp_yes
call :is_lmb9 "%%P%%" && goto is_larp_yes
rem Nerr: its folder has runtime\bin\larp.exe; Aerosine goes into runtime (laid out like larp's folder). A Nerr 7 that was
rem never played has no larp.exe yet: hustler_game.dll is there from the start. Other Hustler builds have that file too,
rem so it only counts with Nerr.exe beside runtime.
if exist "%P%\bin\hustler_game.dll" if exist "%P%\..\Nerr.exe" goto is_larp_yes
if exist "%P%\runtime\bin\larp*.exe" set "P=%P%\runtime" & goto is_larp_yes
if exist "%P%\runtime\bin\hustler_game.dll" if exist "%P%\Nerr.exe" set "P=%P%\runtime" & goto is_larp_yes
if exist "%P%\hustler_game.dll" if exist "%P%\..\..\Nerr.exe" goto is_larp_bin
if not exist "%P%\larp*.exe" exit /b 1
:is_larp_bin
for %%I in ("%P%") do set "PN=%%~nxI"
if /i not "%PN%"=="bin" exit /b 1
for %%I in ("%P%\..") do set "P=%%~fI"
if "%P:~-1%"=="\" set "P=%P:~0,-1%"
:is_larp_yes
set "LARP=%P%"
exit /b 0

rem ---- Is %1 larp-more-better 0.9 or newer? Its larp.exe is beside larp-launcher.exe, not in bin, and Native Setup makes
rem      it, so a folder that was never set up has none (issue #570). larp_runtime.dll is in no older version. A larp.exe in
rem      bin is then a copy someone made for the older installer, or left from 0.8. Read in 0.9.1, 2026-12-28. ----------
:is_lmb9
if not exist "%~1\larp-launcher.exe" exit /b 1
if exist "%~1\COPYRIGHT-GIMZZY.txt" exit /b 1
if exist "%~1\larp_runtime.dll" exit /b 0
if exist "%~1\bin\larp*.exe" exit /b 1
if exist "%~1\release-manifest.json" exit /b 0
if exist "%~1\larp-manifest.json" exit /b 0
exit /b 1

rem ---- Is %1 bandaid's folder? bandaid (dasidk/bandaid) is a fork of larp run from its source folder: its program
rem      is target\release\bandaid.exe (series-x.cmd starts it), beside the source's .larp-root. larp itself built
rem      from source runs the same way (target\release\larp.exe). Takes the source folder, target, target\release or
rem      the .exe itself. Sets BANDAID_DIR to the folder with the program (target\release). ---------------------------
:is_bandaid
if "%~1"=="" exit /b 1
set "BP=%~f1"
if "%BP:~-1%"=="\" set "BP=%BP:~0,-1%"
if exist "%BP%\*" goto is_bandaid_dir
rem A file: the program itself (dragged onto the window).
if /i not "%~x1"==".exe" exit /b 1
set "BP=%~dp1"
set "BP=%BP:~0,-1%"
:is_bandaid_dir
if exist "%BP%\target\release\bandaid*.exe" set "BP=%BP%\target\release" & goto is_bandaid_yes
if exist "%BP%\release\bandaid*.exe" set "BP=%BP%\release" & goto is_bandaid_yes
if exist "%BP%\bandaid*.exe" goto is_bandaid_yes
if exist "%BP%\.larp-root" if exist "%BP%\target\release\larp*.exe" set "BP=%BP%\target\release" & goto is_bandaid_yes
if exist "%BP%\larp*.exe" if exist "%BP%\..\..\.larp-root" goto is_bandaid_yes
exit /b 1
:is_bandaid_yes
set "BANDAID_DIR=%BP%"
exit /b 0

rem ---- Install into bandaid (or larp built from source) -----------------------------------------------
rem %1 the folder with the program (target\release). Laid out like Vodka: no bin folder, so the zip's
rem bin\xinput1_4.dll goes beside the program and mods\ next to it (the loader looks in the folder above first, then
rem in its own mods\). bandaid reads PlayStation pads itself; SDL3.dll goes in only when there is none, as for Vodka.
rem A "cargo clean" deletes target\ and Aerosine with it: run install.bat again after one.
:install_bandaid
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "LD=%R%\xinput1_4.dll"
set "LD_SAME="
call :kind "%%R%%"
set "REC=%KIND%|larp|%R%"
call :wait_closed bandaid.exe bandaid-launcher.exe
if "%RC%"=="1" exit /b 1
if "%KIND%"=="larp (built from source)" call :wait_closed larp.exe
if "%RC%"=="1" exit /b 1
call :in_use "%%LD%%" && goto ib_in_use
if not exist "%LD%" goto ib_mods
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 && set "LD_SAME=1"
if defined LD_SAME goto ib_mods
if exist "%R%\mods\ViceHookLoader.log" goto ib_mods
if exist "%R%\mods\ViceHook.dll" goto ib_mods
echo.
echo  "%R%"
echo    xinput1_4.dll is already there and it isn't ViceHook's loader (another mod's?).
echo    Aerosine needs that file. If you go on, the old one is saved in the Aerosine-backup folder.
if defined YES goto ib_mods
choice /c YN /n /m "    Replace it? (Y/N) "
if errorlevel 2 goto il_skipped
:ib_mods
call :install_mods "%%R%%\mods" "%%KIND%%" "%%R%%" ""
if "%RC%"=="1" exit /b 1
if defined LD_SAME goto ib_loader_ok
call :save_file "%%LD%%" "%%SRC%%\bin\xinput1_4.dll"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
:ib_loader_ok
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
echo    Installed: xinput1_4.dll beside the program (the zip's bin\xinput1_4.dll: it has no bin folder, it
echo    loads the copy beside it).
call :sdl3_into "%%R%%" ""
for %%I in ("%R%\..") do set "UP=%%~fI"
if "%UP:~-1%"=="\" set "UP=%UP:~0,-1%"
if /i not "%UP%"=="%R%" if exist "%UP%\mods\ViceHook.dll" echo    Note: there's another ViceHook.dll in "%UP%\mods". The loader starts that one first: take it out.
echo    In game, open the menu with F4 (%KIND% keeps F5 to F10 as larp does).
echo    Note: "cargo clean" deletes target\ and Aerosine with it; run install.bat again after one.
if not exist "%LOCALAPPDATA%\Aerosine\*" mkdir "%LOCALAPPDATA%\Aerosine" 2>nul
> "%LOCALAPPDATA%\Aerosine\installer-larp-folder.txt" echo "%R%"
exit /b 0
:ib_in_use
echo.
echo  "%R%"
echo    xinput1_4.dll is in use: close the game, then run install.bat again.
set "RC=1"
exit /b 1

rem ---- Install into one Vodka folder --------------------------------------------------------------
rem %1 Vodka's folder (the one with vodka.exe; bin\ when Vodka runs from a bin folder)
:install_vodka
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "LD=%R%\xinput1_4.dll"
set "LD_SAME="
call :kind "%%R%%"
set "V_NAME=Vodka"
if "%KIND%"=="vodka-rdna" set "V_NAME=vodka-rdna"
if "%KIND%"=="Vodka Continued" set "V_NAME=Vodka Continued"
if "%KIND%"=="Tequila" set "V_NAME=Tequila"
set "VEXE=vodka.exe"
set "V_KEYS=F5 to F10"
if "%KIND%"=="Tequila" set "V_KEYS=F1, F3 and F5 to F12"
if "%KIND%"=="Vodka Continued" set "VEXE=vodka-continued.exe"
if "%KIND%"=="Tequila" set "VEXE=tequila.exe"
set "REC=%V_NAME%|larp|%R%"
call :wait_closed %VEXE%
if "%RC%"=="1" exit /b 1
rem Vodka releases before the rename ran as larp.exe (beside vodka-launcher.exe).
if not exist "%R%\%VEXE%" call :wait_closed larp.exe
if "%RC%"=="1" exit /b 1
rem Vodka Continued's native version runs the game as larp.exe, from its cache folder.
if "%KIND%"=="Vodka Continued" call :wait_closed larp.exe
if "%RC%"=="1" exit /b 1
call :in_use "%%LD%%" && goto iv_in_use
rem xinput1_4.dll: Aerosine's loader, an older ViceHook loader, or another mod's file of that name?
rem (Vodka itself doesn't ship one: it uses Windows' own.)
if not exist "%LD%" goto iv_mods
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 && set "LD_SAME=1"
if defined LD_SAME goto iv_mods
if exist "%R%\mods\ViceHookLoader.log" goto iv_mods
if exist "%R%\mods\ViceHook.dll" goto iv_mods
echo.
echo  "%R%"
echo    xinput1_4.dll is already there and it isn't ViceHook's loader (another mod's?).
echo    Aerosine needs that file. If you go on, the old one is saved in the Aerosine-backup folder.
if exist "%R%\vise_core.dll" echo    It's probably VISE's: VISE's mods, and Quit Game in the pause menu, don't work while Aerosine's is there.
if defined YES goto iv_mods
choice /c YN /n /m "    Replace it? (Y/N) "
if errorlevel 2 goto iv_skipped
:iv_mods
set "TQN="
if "%V_NAME%"=="Tequila" if exist "%R%\native\mods\Aerosine.asi" set "TQN=1"
if defined TQN call :tequila_settings
if "%RC%"=="1" exit /b 1
call :install_mods "%%R%%\mods" "%%V_NAME%%" "%%R%%" ""
if "%RC%"=="1" exit /b 1
if defined TQN call :tequila_native
if "%RC%"=="1" exit /b 1
if defined LD_SAME goto iv_loader_ok
call :save_file "%%LD%%" "%%SRC%%\bin\xinput1_4.dll"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
:iv_loader_ok
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
echo    Installed: xinput1_4.dll beside %VEXE% (the zip's bin\xinput1_4.dll: %V_NAME% has no bin folder,
echo    it loads the copy beside %VEXE%).
call :sdl3_into "%%R%%" ""
if /i "%SRC%"=="%R%" echo    You extracted the zip into Vodka's folder: the bin folder it made there isn't used.
rem Aerosine or ViceHook put where nothing loads them (Vodka's folder itself, a bin folder beside it).
for %%F in ("%R%\Aerosine.asi" "%R%\bin\Aerosine.asi") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "an Aerosine.asi in the wrong folder"
for %%F in ("%R%\ViceHook.dll" "%R%\bin\ViceHook.dll") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a ViceHook.dll in the wrong folder"
if "%RC%"=="1" exit /b 1
rem The loader looks in the folder above for mods\ViceHook.dll first (that's larp's layout): one there
rem would start instead of this one.
for %%I in ("%R%\..") do set "UP=%%~fI"
if "%UP:~-1%"=="\" set "UP=%UP:~0,-1%"
if /i not "%UP%"=="%R%" if exist "%UP%\mods\ViceHook.dll" call :vodka_up_warning
echo    In game, open the menu with F4 (%V_NAME% keeps %V_KEYS% for its own keys).
if not exist "%LOCALAPPDATA%\Aerosine\*" mkdir "%LOCALAPPDATA%\Aerosine" 2>nul
set "V_MEMO=installer-vodka-folder.txt"
if "%V_NAME%"=="vodka-rdna" set "V_MEMO=installer-vodka-rdna-folder.txt"
if "%V_NAME%"=="Vodka Continued" set "V_MEMO=installer-vodka-continued-folder.txt"
if "%V_NAME%"=="Tequila" set "V_MEMO=installer-tequila-folder.txt"
> "%LOCALAPPDATA%\Aerosine\%V_MEMO%" echo "%R%"
exit /b 0

rem Aerosine that 0.15.0's install.bat put into Tequila's native folder (0.15.5): its settings come along, unless there
rem are some already, and its files go to the backup.
:tequila_settings
if not exist "%R%\native\mods\Aerosine\*" exit /b 0
if exist "%R%\mods\Aerosine\settings.ini" exit /b 0
xcopy /e /i /q /y "%R%\native\mods\Aerosine" "%R%\mods\Aerosine" >nul 2>&1 || goto im_copy_failed
exit /b 0
:tequila_native
for %%F in (Aerosine.asi ViceHook.dll) do if exist "%R%\native\mods\%%F" set "KS_F=%R%\native\mods\%%F" & call :to_backup "%%KS_F%%" "a copy in Tequila's native folder"
if "%RC%"=="1" exit /b 1
if exist "%R%\native\xinput1_4.dll" if exist "%R%\native\mods\ViceHookLoader.log" set "KS_F=%R%\native\xinput1_4.dll" & call :to_backup "%%KS_F%%" "a loader in Tequila's native folder"
exit /b 0

:vodka_up_warning
echo.
echo    Note: there's another ViceHook.dll in "%UP%\mods" (the folder above Vodka's).
echo    The loader starts that one, not this install, so Aerosine may be an older copy or not start.
echo    Move Vodka's folder out of "%UP%", or take that mods folder out of it. Nothing was changed there.
exit /b 0

:iv_in_use
echo.
echo  "%R%"
echo    xinput1_4.dll is in use: close Vodka, then run install.bat again.
set "RC=1"
exit /b 1

:iv_skipped
echo    Skipped this folder; nothing was changed in it.
exit /b 0

rem ---- SDL 3 for the layer, only where it's needed (0.11.1, #108) ---------------------------------------
rem %1 the folder the layer loads SDL3.dll from (larp's bin, the folder with vodka.exe; its program is there too)
rem %2 how to name it ("bin\")
rem Plain larp read PlayStation, Switch and most other pads only through SDL3.dll, which its package lacks, so the zip
rem carries one (sdl3\SDL3.dll, SDL 3.4.22). larp's forks since (LarpCity, larp-amd, Vodka, bandaid, ...) read
rem DualSense and DualShock 4 pads themselves over HID, and only while SDL3.dll is absent: that reader is what sends
rem the adaptive triggers, the light bar, the R2 notch and the PS5 rumble. With SDL3.dll there, SDL reads the pads and
rem none of that happens (#108, fentmonster). So, for a layer with that reader of its own ("PlayStation pad connected"
rem in its program, as Aerosine checks it in game):
rem   - SDL3.dll goes in only when a pad is connected that neither the layer nor Aerosine reads (not an Xbox, PlayStation
rem     or Switch Pro pad: an 8BitDo pad in D-input mode, a generic USB or Bluetooth pad). A Switch Pro pad is shown to the
rem     game as an Xbox pad by Aerosine;
rem   - Aerosine's own copy from an earlier install (byte for byte the zip's) is taken out to the backup folder, under the
rem     same rule;
rem   - a layer's own SDL3.dll (anything else) is never touched, and SDL3.keep beside it keeps whatever is there.
rem A layer without that reader (plain larp) gets the zip's copy when it has none, as before.
:sdl3_into
if not exist "%SRC%\sdl3\SDL3.dll" exit /b 0
if /i "%~f1"=="%SRC%\sdl3" exit /b 0
if exist "%~1\SDL3.keep" exit /b 0
set "OWN_PS="
findstr /m /l /c:"PlayStation pad connected" "%~1\*.exe" >nul 2>&1 && set "OWN_PS=1"
if not defined OWN_PS goto sdl3_plain
call :other_pads
if exist "%~1\SDL3.dll" goto sdl3_own_have
if "%OTHER_PADS%"=="0" goto sdl3_own_skip
if "%OTHER_PADS%"=="?" goto sdl3_own_skip
copy /y "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 || goto sdl3_failed
fc /b "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 || goto sdl3_failed
echo    Installed: %~2SDL3.dll (SDL 3), for the pad connected that the layer can't read itself. With it the
echo    layer reads every pad through SDL: a DualSense's adaptive triggers and light bar stay off.
exit /b 0
:sdl3_own_skip
echo    Not installed: %~2SDL3.dll. The layer reads PlayStation pads itself (adaptive triggers, light bar), and
echo    Aerosine shows a Switch Pro pad to it as an Xbox pad. Another kind of pad (8BitDo, generic)? Copy
echo    sdl3\SDL3.dll yourself into "%~1", with an empty SDL3.keep file beside it.
exit /b 0
:sdl3_own_have
fc /b "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 || goto sdl3_own_layers
if not "%OTHER_PADS%"=="0" if not "%OTHER_PADS%"=="?" echo    Kept: %~2SDL3.dll, for the pad connected that the layer can't read itself (a DualSense's adaptive triggers stay off with it).
if not "%OTHER_PADS%"=="0" if not "%OTHER_PADS%"=="?" exit /b 0
set "RC_SDL=%RC%"
call :make_backup
if not exist "%BK%\*" set "RC=%RC_SDL%" & goto sdl3_out_failed
set "DEST=%BK%\SDL3.dll"
if exist "%DEST%" set "DEST=%BK%\SDL3-%RANDOM%.dll"
move /y "%~1\SDL3.dll" "%DEST%" >nul 2>&1 || goto sdl3_out_failed
echo    Took out %~2SDL3.dll (Aerosine's copy from an earlier install; it's in the Aerosine-backup folder): the layer
echo    reads PlayStation pads itself again, with their adaptive triggers and light bar.
exit /b 0
:sdl3_out_failed
echo    Couldn't take out %~2SDL3.dll (in use?). It turns a DualSense's adaptive triggers off: close the game and
echo    run install.bat again, or delete it yourself. The rest is installed.
exit /b 0
:sdl3_own_layers
echo    Kept the layer's own %~2SDL3.dll (with it the layer reads its pads through SDL).
exit /b 0
:sdl3_plain
if exist "%~1\SDL3.dll" goto sdl3_have
copy /y "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 || goto sdl3_failed
fc /b "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 || goto sdl3_failed
echo    Installed: %~2SDL3.dll (SDL 3; there was none), so the layer reads PlayStation, Switch and other pads.
exit /b 0
:sdl3_have
fc /b "%SRC%\sdl3\SDL3.dll" "%~1\SDL3.dll" >nul 2>&1 && exit /b 0
echo    Kept the layer's own %~2SDL3.dll.
exit /b 0
:sdl3_failed
echo    Couldn't copy SDL3.dll to "%~1" (only pads the layer can't read itself need it; Aerosine's menu reads
echo    PlayStation and Switch Pro pads anyway). The rest is installed.
exit /b 0

rem ---- A pad connected that neither the layer nor Aerosine reads (once per run) ---------------------------------
rem OTHER_PADS: how many game controllers Windows has working now (HID gamepads and joysticks, by their usage, so in
rem any language, with a vendor id: USB, Bluetooth and Bluetooth LE) that aren't Xbox (045E), Sony (054C) or a Switch
rem Pro pad (057E 2009); "?" if it couldn't tell (then nothing is added, and Aerosine's old copy is taken out).
:other_pads
if defined OTHER_PADS exit /b 0
rem tests\installer stands in for the pads Windows has (S9, S10); never set outside the tests.
if defined AEROSINE_TEST_OTHER_PADS set "OTHER_PADS=%AEROSINE_TEST_OTHER_PADS%" & exit /b 0
set "OTHER_PADS=?"
for /f "delims=" %%N in ('powershell -NoProfile -NonInteractive -Command "try { $n=0; foreach ($d in @(Get-CimInstance -ClassName Win32_PnPEntity -Filter 'PNPClass=''HIDClass'' AND ConfigManagerErrorCode=0' -ErrorAction Stop)) { if ((@($d.CompatibleID) -join ' ') -notmatch 'HID_DEVICE_UP:0001_U:000[45]') { continue }; $m=[regex]::Match([string]$d.DeviceID, 'VID[_&]([0-9A-F]+).*?PID[_&]([0-9A-F]+)', 'IgnoreCase'); if (-not $m.Success) { continue }; $v=$m.Groups[1].Value.ToUpper(); $v=$v.Substring([Math]::Max(0, $v.Length - 4)); $p=$m.Groups[2].Value.ToUpper(); if ($p.Length -gt 4) { $p=$p.Substring(0, 4) }; if ($v -eq '045E' -or $v -eq '054C' -or ($v -eq '057E' -and $p -eq '2009')) { continue }; $n++ }; 'n=' + $n } catch { 'n=?' }" 2^>nul') do set "OTHER_PADS=%%N"
if "%OTHER_PADS:~0,2%"=="n=" (set "OTHER_PADS=%OTHER_PADS:~2%") else set "OTHER_PADS=?"
if "%OTHER_PADS%"=="" set "OTHER_PADS=?"
exit /b 0

rem ---- Install into one folder :is_larp or :is_vodka found ------------------------------------------
:install_any
set "KS_AY=%~1"
call :kind "%%KS_AY%%"
if "%KIND%"=="Vodka" goto install_any_vodka
if "%KIND%"=="Vodka Continued" goto install_any_vodka
if "%KIND%"=="Tequila" goto install_any_vodka
if "%KIND%"=="vodka-rdna" goto install_any_vodka
if "%KIND%"=="MiniXS" goto install_any_minixs
rem bandaid's own zip (0.0.4) is laid out like larp: bin\larp.exe beside Bandaid.exe.
if "%KIND%"=="bandaid" if exist "%KS_AY%\bin\larp*.exe" goto install_any_larp
if "%KIND%"=="bandaid" goto install_any_bandaid
if "%KIND%"=="Nerr 7" goto install_any_nerr7
if "%KIND%"=="larp (built from source)" goto install_any_bandaid
if "%KIND%"=="SHADDER" goto install_any_shadder
if "%KIND%"=="larp-more-better" goto install_any_lmb
if "%KIND%"=="Coroq" goto install_any_coroq
if "%KIND%"=="DarlingLucia" goto install_any_lucia
if "%KIND%"=="Suspect" goto install_any_suspect
if "%KIND%"=="Leila" goto install_any_leila
if defined OW goto install_any_own
if "%KIND%"=="other" goto install_any_other
if "%KIND%"=="VIctory Bogdy" goto install_any_bogdy
if "%KIND%"=="VIctory / foxhound / Ocean Drive" goto install_any_v
if "%KIND%"=="darner" goto install_any_d
:install_any_larp
call :install_larp "%%KS_AY%%"
exit /b
:install_any_nerr7
call :install_nerr7 "%%KS_AY%%"
exit /b
:install_any_minixs
call :install_minixs
exit /b
:install_any_vodka
call :install_vodka "%%KS_AY%%"
exit /b
:install_any_bandaid
call :install_bandaid "%%KS_AY%%"
exit /b
:install_any_shadder
call :install_shadder "%%KS_AY%%"
exit /b
:install_any_lmb
call :install_lmb "%%KS_AY%%"
exit /b
:install_any_coroq
call :install_coroq
exit /b
:install_any_suspect
call :install_suspect
exit /b
:install_any_leila
call :install_leila
exit /b
:install_any_other
call :install_other
exit /b
:install_any_own
call :install_own
exit /b
:install_any_bogdy
call :install_bogdy "%%KS_AY%%"
exit /b
:install_any_lucia
call :install_lucia "%%KS_AY%%"
exit /b
rem VIctory's and darner's folders picked from the list, in the VIctory / darner zip
:install_any_v
call :wait_closed victory.exe foxhound.exe OceanDrive.exe
if "%RC%"=="1" exit /b 1
set "REC=VIctory / foxhound / Ocean Drive|vd|victory"
call :install_mods "%%VIC%%\mods" "VIctory / foxhound / Ocean Drive" "%%VIC%%" "F7"
exit /b
:install_any_d
call :wait_closed darner.exe
if "%RC%"=="1" exit /b 1
call :install_darner
exit /b

rem ---- Which one is folder %1 (as :is_larp, :is_vodka, :is_bandaid and :minixs_found set it)? Sets KIND: larp,
rem      larp-more-better, Nerr, Vodka, bandaid, larp (built from source), SHADDER or MiniXS (MiniXS's entry in the list is its mods folder, %LOCALAPPDATA%\larp\mods). ----
:kind
set "KIND=larp"
set "OW="
if defined OTH if /i "%~f1"=="%OTH%" set "KIND=other" & exit /b 0
if /i "%~f1"=="%LOCALAPPDATA%\larp\mods" set "KIND=MiniXS" & exit /b 0
if /i "%~f1"=="%CQK%" set "KIND=Coroq" & exit /b 0
if /i "%~f1"=="%SUH%\mods" set "KIND=Suspect" & exit /b 0
if /i "%~f1"=="%LEM%" set "KIND=Leila" & exit /b 0
set "KS_OP=%~f1"
call :own_kind && exit /b 0
if /i "%~f1"=="%LOCALAPPDATA%\DarlingLucia" set "KIND=DarlingLucia" & exit /b 0
if exist "%~1\DarlingLucia Launcher.exe" set "KIND=DarlingLucia" & exit /b 0
if exist "%~1\victory-amd.exe" set "KIND=VIctory Bogdy" & exit /b 0
if defined VIC if /i "%~f1"=="%VIC%\mods" set "KIND=VIctory / foxhound / Ocean Drive" & exit /b 0
if defined DAR if /i "%~f1"=="%DAR%\mods" set "KIND=darner" & exit /b 0
if exist "%~1\vodka-continued.exe" set "KIND=Vodka Continued" & exit /b 0
if exist "%~1\tequila.exe" set "KIND=Tequila" & exit /b 0
if exist "%~1\vodka.exe" goto kind_vodka
if exist "%~1\engine\shadder*.exe" set "KIND=SHADDER" & exit /b 0
if exist "%~1\bin\hustler_game.dll" if exist "%~1\..\Nerr.exe" set "KIND=Nerr 7" & exit /b 0
set "KS_K=%~1"
call :is_lmb9 "%%KS_K%%" && goto kind_lmb
rem larp-more-better: 0.6.3 has BUILD.txt beside bin and starts it "larp-more-better"; 0.8.1 has it in bin, "LarpMoreBetter".
if exist "%~1\bin\larp*.exe" findstr /b /i /l /c:"larp-more-better" /c:"LarpMoreBetter" "%~1\BUILD.txt" "%~1\bin\BUILD.txt" >nul 2>&1 && goto kind_lmb
if exist "%~1\bin\larp*.exe" findstr /b /i /l /c:"# larp-more-better" /c:"# LarpMoreBetter" "%~1\README.md" >nul 2>&1 && goto kind_lmb
if exist "%~1\bandaid*.exe" set "KIND=bandaid" & exit /b 0
if exist "%~1\larp*.exe" if exist "%~1\..\..\.larp-root" set "KIND=larp (built from source)" & exit /b 0
if exist "%~1\larp.exe" if exist "%~1\vodka-launcher.exe" set "KIND=Vodka" & exit /b 0
for %%I in ("%~1\..") do if exist "%%~fI\Nerr Launcher.exe" set "KIND=Nerr"
for %%I in ("%~1\..") do if exist "%%~fI\Nerr.exe" set "KIND=Nerr"
exit /b 0
rem vodka.exe: Vodka, or vodka-rdna (VGLALALA's AMD fork of Vodka: the same vodka.exe and vodka-launcher.exe, the same keys;
rem its README starts "# vodka-rdna")
:kind_lmb
set "KIND=larp-more-better"
exit /b 0
:kind_vodka
set "KIND=Vodka"
findstr /b /l /c:"# vodka-rdna" "%~1\README.md" >nul 2>&1 && set "KIND=vodka-rdna"
exit /b 0

rem ---- larp-more-better ---------------------------------------------------------------------------
rem larp-more-better (git.gtahub.st/larp-more-better) is larp's layout (bin\larp.exe, bin\larp-znver5.exe on Zen 5,
rem larp-launcher.exe, series-x.cmd), with a plugin loader of its own: its larp.exe loads the .dll and .asi plugins in
rem mods\ (or bin\mods\) and, when it finds ViceHook's loader in bin, skips it and starts mods\ViceHook.dll itself. So
rem Aerosine goes in mods\ with no loader, and a loader an earlier larp-style install put in bin goes to Aerosine-backup.
rem Its keys are larp's (F5-F10) and Ctrl+F12: Aerosine's menu is F4, First Person End. Read in v0.6.3, 2026-12-17; the same in
rem v0.8.1, 2026-12-24.
rem 0.9 (read in 0.9.1, 2026-12-28) has larp.exe in its own folder. It loads an xinput1_4.dll beside it before it checks its
rem hooks in the game, and only then the mods folders. ViceHook hooks PLAYER_PED_ID, one of the functions it checks: started
rem by our loader there, the check fails ("misdirected extra detour") and the game stops with 0x80004005 (issue #594). From
rem mods it starts after the check. So the loader goes from beside larp.exe too. The mods folders, in order: the one above
rem its own folder, its own, %LOCALAPPDATA%\larp\mods; a file name it has already loaded is skipped.
:install_lmb
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "REC=larp-more-better|larp|%R%"
call :wait_closed larp.exe larp-znver5.exe
if "%RC%"=="1" exit /b 1
call :in_use "%%R%%\bin\xinput1_4.dll" && goto im_in_use
set "LMB_LD="
call :our_loader "%%R%%\bin\xinput1_4.dll" "%%R%%\mods\ViceHookLoader.log" && set "LMB_LD=1"
set "LMB9="
set "LMB_LD9="
call :is_lmb9 "%%R%%" && set "LMB9=1"
if not defined LMB9 goto lmb_mods
call :in_use "%%R%%\xinput1_4.dll" && goto im_in_use
rem Without the log: it can't tell which of the two files was ours, and another mod's stays.
call :our_loader "%%R%%\xinput1_4.dll" "" && set "LMB_LD9=1"
:lmb_mods
call :install_mods "%%R%%\mods" "larp-more-better" "%%R%%" "F4 (larp-more-better keeps F5 to F10 and Ctrl+F12 for its own keys)"
if "%RC%"=="1" exit /b 1
if defined LMB_LD call :to_backup "%%R%%\bin\xinput1_4.dll" "the larp loader in bin (larp-more-better loads mods\ itself)"
if "%RC%"=="1" exit /b 1
if defined LMB_LD9 call :to_backup "%%R%%\xinput1_4.dll" "the larp loader beside larp.exe (larp-more-better 0.9 can stop at startup with it)"
if "%RC%"=="1" exit /b 1
rem Only the first ViceHook that starts is used, and an older one here can start before the one in mods.
for %%F in ("%R%\bin\Aerosine.asi" "%R%\Aerosine.asi") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "an Aerosine.asi in the wrong folder"
for %%F in ("%R%\bin\ViceHook.dll" "%R%\ViceHook.dll") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a ViceHook.dll in the wrong folder"
if "%RC%"=="1" exit /b 1
if not defined LMB9 goto lmb_done
if exist "%R%\xinput1_4.dll" echo    Note: another mod's xinput1_4.dll is beside larp.exe. If the game doesn't start, move that file away first.
for %%I in ("%R%\..") do set "KS_UP=%%~fI"
if "%KS_UP:~-1%"=="\" set "KS_UP=%KS_UP:~0,-1%"
if exist "%KS_UP%\mods\ViceHook.dll" echo    Note: there is another ViceHook one folder up, and it starts instead of this one. Move that folder away:
if exist "%KS_UP%\mods\ViceHook.dll" echo      "%KS_UP%\mods"
:lmb_done
> "%LOCALAPPDATA%\Aerosine\installer-larp-folder.txt" echo "%R%"
exit /b 0

rem ---- SHADDER --------------------------------------------------------------------------------------
rem SHADDER (shadder6/SHADDER) is a fork of larp: Shadder.exe (its launcher) beside engine\shadder-v10-engine.exe (the
rem engine, larp's own apps\larp). Its engine loads every .dll in engine\mods itself (larp's mods loader: worldsmith.dll
rem ships there, switched on) and leaves .asi files to ViceHook, so Aerosine goes in engine\mods with no loader. Its keys
rem are Vodka's (F5-F10, [ and ]) and F11: Aerosine's menu is F4 under it. Read in SHADDER v10.0, 2026-12-17.
:install_shadder
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "REC=SHADDER|larp|%R%"
set "SE="
for %%E in ("%R%\engine\shadder*-engine.exe") do set "SE=%%~nxE"
rem SHADDER Native (0.15.5; read in the release of 2026-12-29): engine\shadder-native.exe and shadder-classic.exe instead. Its
rem native game runs in engine\native\tequila.exe.
set "KS_SHN="
if not defined SE set "SE=shadder-native.exe" & set "KS_SHN=tequila.exe"
call :wait_closed Shadder.exe %SE% shadder-classic.exe shadder-legacy-engine.exe shadder-nort-engine.exe %KS_SHN%
if "%RC%"=="1" exit /b 1
rem SHADDER 12: its launcher sets engine\mods up again at every Play, from a Kerosene of its own in engine\mods-optional, and
rem deletes ViceHook.dll there otherwise. Aerosine would stop starting, or run beside Kerosene: nothing is installed.
if exist "%R%\engine\mods-optional\Kerosene.asi" goto shadder_12
call :install_mods "%%R%%\engine\mods" "SHADDER" "%%R%%" "F4 (SHADDER keeps F5 to F11, Insert, Home, [ and ] for its own keys)"
if "%RC%"=="1" exit /b 1
rem A loader beside the engine (the larp zip's bin\xinput1_4.dll copied there) would start ViceHook a second time.
if exist "%R%\engine\xinput1_4.dll" fc /b "%SRC%\bin\xinput1_4.dll" "%R%\engine\xinput1_4.dll" >nul 2>&1 && call :to_backup "%%R%%\engine\xinput1_4.dll" "the larp loader beside SHADDER's engine (SHADDER loads engine\mods itself)"
if exist "%R%\engine\mods\worldsmith.dll" echo    Note: SHADDER's built-in trainer (worldsmith) also opens on RB + d-pad left. Switch it off in
if exist "%R%\engine\mods\worldsmith.dll" echo    SHADDER's Launcher ^> Mods ^> Trainer Mod Menu, or give Aerosine another combo in Settings ^> Hotkeys.
> "%LOCALAPPDATA%\Aerosine\installer-larp-folder.txt" echo "%R%"
exit /b 0

:shadder_12
echo.
echo  "%R%"
echo    This is SHADDER 12 or SHADDER Native. Its launcher sets the mods folder up again at every Play and only keeps
echo    Kerosene, by its file name, so Aerosine doesn't work there yet. Use SHADDER 11 or older, or another emulator
echo    from INSTALL.txt.
goto il_skipped

rem ---- Is %1 SHADDER? Its folder (Shadder.exe and engine\), Shadder.exe, its engine folder or engine .exe, or
rem      engine\mods. Sets SHADDER to the folder with Shadder.exe. ------------------------------------------------------
:is_shadder
if "%~1"=="" exit /b 1
set "SP=%~f1"
if "%SP:~-1%"=="\" set "SP=%SP:~0,-1%"
if not exist "%SP%\*" for %%I in ("%SP%") do set "SP=%%~dpI."
for %%I in ("%SP%") do set "SP=%%~fI"
if "%SP:~-1%"=="\" set "SP=%SP:~0,-1%"
if exist "%SP%\engine\shadder*.exe" goto is_shadder_yes
for %%I in ("%SP%\..") do set "SP=%%~fI"
if "%SP:~-1%"=="\" set "SP=%SP:~0,-1%"
if exist "%SP%\engine\shadder*.exe" goto is_shadder_yes
for %%I in ("%SP%\..") do set "SP=%%~fI"
if "%SP:~-1%"=="\" set "SP=%SP:~0,-1%"
if not exist "%SP%\engine\shadder*.exe" exit /b 1
:is_shadder_yes
set "SHADDER_DIR=%SP%"
exit /b 0
:add_shadder
call :add_cand "%%SHADDER_DIR%%"
exit /b 0

rem ---- Coroq ----------------------------------------------------------------------------------------
rem Coroq (coroq.app, a fork of Kelvaroq, 0.15.5) maps the game itself and starts another DLL with it only as a "script
rem hook": a DLL with Coroq's own export, listed by its full path under "scriptHooks" in its settings file. ViceHook.dll has
rem that export since 0.33.2, and starts the .asi files beside it. Everything goes in %LOCALAPPDATA%\Coroq\aerosine: the
rem settings file is one for every copy of Coroq (%APPDATA%\Coroq\settings, installed or portable), and Coroq's updates and
rem cleanups leave that folder alone. Not in its mods folder, whose .dll files its Mods tab offers one by one. With a
rem ViceHook.dll of the player's own in the list, Aerosine goes beside that one (coroq_place).
rem Aerosine's keys there: F7 (Coroq keeps F9 to F12 and Insert).
:install_coroq
set "REC=Coroq|any|coroq"
call :wait_closed Coroq.exe coroq-desktop.exe coroq-cli.exe coroq-engine.exe coroq-engine-znver4.exe coroq-engine-znver5.exe coroq-watch.exe coroq-nvprofile.exe
if "%RC%"=="1" exit /b 1
call :in_use "%%CQK%%\ViceHook.dll" && goto im_in_use
rem An older place of ours in Coroq's settings (set up by hand, say): its settings come along when there are none here yet.
set "KS_CSET=%CQR%\settings"
set "KS_CNEW=%CQK%"
if exist "%KS_CSET%" if not exist "%KS_CNEW%\Aerosine\*" powershell -NoProfile -NonInteractive -Command "$to=$env:KS_CNEW+'\Aerosine'; $made=$false; try { Add-Type -AssemblyName System.Web.Extensions; $s=New-Object System.Web.Script.Serialization.JavaScriptSerializer; $s.MaxJsonLength=[int]::MaxValue; $j=$s.DeserializeObject([IO.File]::ReadAllText($env:KS_CSET)); foreach ($x in @($j['scriptHooks'])) { if (([string]$x) -match '(?i)(\\|/)ViceHookCoroq\.dll$') { $d=Split-Path -Parent $x; if (Test-Path -LiteralPath ($d+'\Aerosine') -PathType Container) { New-Item -ItemType Directory -Force -Path $env:KS_CNEW | Out-Null; $made=$true; Copy-Item -LiteralPath ($d+'\Aerosine') -Destination $env:KS_CNEW -Recurse -Force -ErrorAction Stop; if (Test-Path -LiteralPath ($d+'\ViceHook.ini')) { Copy-Item -LiteralPath ($d+'\ViceHook.ini') -Destination $env:KS_CNEW -Force -ErrorAction Stop }; exit 10 } } }; exit 0 } catch { if ($made) { Remove-Item -LiteralPath $to -Recurse -Force -ErrorAction SilentlyContinue }; exit 1 }"
if "%ERRORLEVEL%"=="10" echo    Your settings from the older Aerosine folder in Coroq's script hooks are kept.
call :install_mods "%%CQK%%" "Coroq" "%%CQL%%" "F7 (Coroq keeps F9 to F12 and Insert for its own keys)"
if "%RC%"=="1" exit /b 1
rem The starter of an earlier try of ours: ViceHook.dll does that itself now.
if exist "%CQK%\ViceHookCoroq.dll" set "KS_F=%CQK%\ViceHookCoroq.dll" & call :to_backup "%%KS_F%%" "an older starter for Coroq"
rem The switch: our DLL in "scriptHooks" (and out of "scriptHooksOff"), also for a game with a list of its own ("ownMods").
rem Everything else in the file must read the same afterwards, or nothing is written. An older place of ours is replaced.
rem 0 on already, 10 switched on, 2 no settings file yet, 3 a file Coroq itself wouldn't take, 4 its 16 hooks are used up,
rem 5 a list there starts another ViceHook.dll already.
set "KS_CSET=%CQR%\settings"
set "KS_HOOK=%CQK%\ViceHook.dll"
set "KS_CBK=%BK%\coroq-settings.json"
powershell -NoProfile -NonInteractive -Command "try { $f=$env:KS_CSET; $h=[IO.Path]::GetFullPath($env:KS_HOOK); if (-not (Test-Path -LiteralPath $f)) { exit 2 }; Add-Type -AssemblyName System.Web.Extensions; $s=New-Object System.Web.Script.Serialization.JavaScriptSerializer; $s.MaxJsonLength=[int]::MaxValue; $t=[IO.File]::ReadAllText($f); try { $j=$s.DeserializeObject($t) } catch { exit 3 }; if ($j -isnot [Collections.IDictionary] -or -not $j.ContainsKey('schema_version')) { exit 3 }; $re='(?i)(\\|/)ViceHook(Coroq|Kelvaroq)\.dll$'; $script:full=$false; $script:two=$false; function Fix($d,$must) { $on=New-Object Collections.ArrayList; $has=$false; foreach ($x in @($d['scriptHooks'])) { if ($x -and ([string]$x) -notmatch $re) { if (([string]$x) -ieq $h) { if ($has) { continue }; $has=$true } elseif (([string]$x) -match '(?i)(\\|/)ViceHook\.dll$' -and (Test-Path -LiteralPath $x)) { if ($must) { $script:two=$true }; return }; [void]$on.Add([string]$x) } }; if (-not $has) { if ($on.Count -ge 16) { if ($must) { $script:full=$true }; return }; [void]$on.Add($h) }; $d['scriptHooks']=[string[]]$on.ToArray(); if ($d['scriptHooksOff']) { $no=New-Object Collections.ArrayList; foreach ($x in @($d['scriptHooksOff'])) { if ($x -and ([string]$x) -notmatch $re -and ([string]$x) -ine $h) { [void]$no.Add([string]$x) } }; $d['scriptHooksOff']=[string[]]$no.ToArray() } }; function Bare($q) { $k=$s.DeserializeObject($q); foreach ($d in @($k)+@($k['library'])) { if ($d -is [Collections.IDictionary]) { [void]$d.Remove('scriptHooks'); [void]$d.Remove('scriptHooksOff') } }; $s.Serialize($k) }; $was=$s.Serialize($j); Fix $j $true; foreach ($g in @($j['library'])) { if ($g -is [Collections.IDictionary] -and ($g['ownMods'] -eq $true -or @($g['scriptHooks']).Where({ $_ }).Count)) { Fix $g ($g['ownMods'] -eq $true) } }; if ($script:two) { exit 5 }; if ($script:full) { exit 4 }; $n=$s.Serialize($j); if ($n -ceq $was) { exit 0 }; if ((Bare $n) -cne (Bare $t)) { exit 3 }; New-Item -ItemType Directory -Force -Path (Split-Path -Parent $env:KS_CBK) | Out-Null; [IO.File]::Copy($f,$env:KS_CBK,$true); $m=$f+'.aerosine'; [IO.File]::WriteAllText($m,$n,(New-Object Text.UTF8Encoding($false))); [IO.File]::Copy($m,$f,$true); [IO.File]::Delete($m); exit 10 } catch { if ($m) { try { [IO.File]::Delete($m) } catch { } }; exit 1 }"
set "CQRC=%ERRORLEVEL%"
if "%CQRC%"=="0" echo    Aerosine is on in Coroq's settings.
if "%CQRC%"=="0" exit /b 0
if "%CQRC%"=="10" echo    Switched on in Coroq: its settings start Aerosine with the game now (old file: "%KS_CBK%").
if "%CQRC%"=="10" exit /b 0
set "MORE=1"
echo.
if "%CQRC%"=="2" echo    ONE MORE STEP: start Coroq once, close it, then run install.bat again: it switches Aerosine on in Coroq's
if "%CQRC%"=="2" echo    settings, which Coroq makes when it first starts.
if "%CQRC%"=="2" exit /b 0
if "%CQRC%"=="5" echo    A mod list in Coroq starts another ViceHook.dll already, and only one can run: take that one out on the Mods tab.
if "%CQRC%"=="4" echo    Coroq takes 16 script hooks and all 16 are used: take one out on a game's Mods tab.
echo    Couldn't switch Aerosine on in "%KS_CSET%". The file wasn't changed.
echo    ONE MORE STEP: in Coroq, open the game's page, Mods tab, Add a mod..., and pick
echo      "%KS_HOOK%"
exit /b 0
rem A ViceHook.dll that Coroq starts already, not in our folder: Aerosine goes beside it. ? is a path this console can't pass on.
:coroq_place
set "KS_COWN=%CQK%"
set "CQP="
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "try { Add-Type -AssemblyName System.Web.Extensions; $s=New-Object System.Web.Script.Serialization.JavaScriptSerializer; $s.MaxJsonLength=[int]::MaxValue; $j=$s.DeserializeObject([IO.File]::ReadAllText($env:KS_CSET)); foreach ($x in @($j['scriptHooks'])) { if (([string]$x) -match '(?i)(\\|/)ViceHook\.dll$' -and (Test-Path -LiteralPath $x)) { $d=[IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($x)); if ($d -ine $env:KS_COWN) { $e=[Console]::OutputEncoding; if ($e.GetString($e.GetBytes($d)) -cne $d) { '?' } else { $d } }; break } } } catch { }" 2^>nul') do set "CQP=%%P"
if not defined CQP exit /b 0
if "%CQP%"=="?" exit /b 0
set "CQK=%CQP%"
exit /b 0

rem ---- Is %1 Coroq? (the word coroq, Coroq.exe or its folder, or %LOCALAPPDATA%\Coroq or its aerosine folder) --------
:is_coroq
if "%~1"=="" exit /b 1
set "ANYC=%CQK%"
if /i "%~1"=="coroq" exit /b 0
if /i "%~nx1"=="Coroq.exe" exit /b 0
if /i "%~nx1"=="coroq-desktop.exe" exit /b 0
if exist "%~f1\Coroq.exe" if exist "%~f1\native\coroq-engine*.exe" exit /b 0
if exist "%~f1\coroq-engine*.exe" exit /b 0
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if /i "%DP%"=="%CQL%" exit /b 0
if /i "%DP%"=="%CQK%" exit /b 0
if /i "%DP%"=="%CQL%\mods" exit /b 0
set "ANYC="
exit /b 1
rem Coroq used on this PC? It makes its settings file when it first starts.
:coroq_found
if exist "%CQR%\settings" call :add_cand "%%CQK%%" & exit /b 0
if exist "%CQK%\Aerosine.asi" call :add_cand "%%CQK%%"
exit /b 0

rem ---- Suspect --------------------------------------------------------------------------------------
rem Suspect (DKSus17/Suspect, 0.15.5): a launcher with two engines, Suspect Native (built on darner) and Suspect Classic. Both
rem load the .dll and .asi files in the mods folder of its data folder themselves (ViceHook.dll first, and leave the .asi
rem files beside it to that one): no loader, no setting. Its updates leave that folder alone. Aerosine's keys: F6 with
rem Native, F4 with Classic. Read in the 3.2.0 launcher's and engines' source, 2026-12-29.
rem Its data folder, as its launcher finds it (SUH): SUSPECT_HOME (before 3.0.0 VICTORY_SUSPECT_HOME), the folder named in
rem %LOCALAPPDATA%\Suspect\home.txt, else %LOCALAPPDATA%\Suspect; %LOCALAPPDATA%\VIctorySuspect is what it was called before
rem 3.0.0, and counts while there is an engine or a save in it and none in the new one. SU_BAD: home.txt can't be followed.
:suspect_home
set "SU_BAD="
set "SUH=%LOCALAPPDATA%\Suspect"
if defined VICTORY_SUSPECT_HOME set "SUH=%VICTORY_SUSPECT_HOME:"=%"
if defined SUSPECT_HOME set "SUH=%SUSPECT_HOME:"=%"
if defined SUSPECT_HOME goto suspect_home_end
if defined VICTORY_SUSPECT_HOME goto suspect_home_end
if exist "%SUH%\home.txt" goto suspect_home_note
set "KS_SO=%LOCALAPPDATA%\VIctorySuspect"
if not exist "%KS_SO%\*" exit /b 0
if not exist "%SUH%\*" set "SUH=%KS_SO%" & exit /b 0
set "KS_SD="
for %%X in (versions data native) do if exist "%SUH%\%%X\*" if exist "%SUH%\launcher\home.lock" set "KS_SD=1"
if defined KS_SD exit /b 0
for %%X in (versions data native) do if exist "%KS_SO%\%%X\*" set "SUH=%KS_SO%"
exit /b 0
:suspect_home_note
set "KS_SN=%SUH%\home.txt"
set "KS_SO="
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "try { $d=[IO.File]::ReadAllText($env:KS_SN).Trim(); if ([IO.Path]::IsPathRooted($d) -and [IO.Directory]::Exists($d)) { $e=[Console]::OutputEncoding; if ($e.GetString($e.GetBytes($d)) -ceq $d) { $d } } } catch { }" 2^>nul') do set "KS_SO=%%P"
if not defined KS_SO set "SU_BAD=1" & exit /b 0
set "SUH=%KS_SO%"
:suspect_home_end
for %%I in ("%SUH%") do set "SUH=%%~fI"
if "%SUH:~-1%"=="\" set "SUH=%SUH:~0,-1%"
exit /b 0
:install_suspect
set "REC=Suspect|any|suspect"
if defined SU_BAD goto suspect_bad
call :wait_closed suspect-classic.exe suspect-classic-znver5.exe victory-suspect.exe victory-suspect-znver5.exe suspect-native.exe victory-suspect-native.exe
if "%RC%"=="1" exit /b 1
call :install_mods "%%SUH%%\mods" "Suspect" "%%SUH%%" "F6 with Suspect Native, F4 with Suspect Classic (the other F keys are its own)"
if "%RC%"=="1" exit /b 1
call :switched_off "%%SUH%%\mods"
exit /b
:suspect_bad
echo.
echo  Suspect's data folder is named in "%SUH%\home.txt", and this window can't use that folder: it isn't there now, or
echo  its name has letters this window can't pass on. Nothing was installed. Copy everything in this zip's mods folder
echo  into the mods folder there yourself (in Suspect: Mods, Open the folder).
set "RC=1"
exit /b 1
rem Switched off in the launcher: the file is there as <name>.disabled. This install switches it on again.
:switched_off
for %%F in ("%~1\Aerosine.asi.disabled" "%~1\ViceHook.dll.disabled") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a switched-off copy"
if "%RC%"=="1" exit /b 1
exit /b 0
rem ---- Is %1 Suspect? (the word suspect, its launcher or an engine of it, the folder with one, its data folder or the mods
rem      folder in it) -------------------------------------------------------------------------------------------------------
:is_suspect
if "%~1"=="" exit /b 1
set "ANYC=%SUH%\mods"
if /i "%~1"=="suspect" exit /b 0
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if /i "%DP%"=="%SUH%" exit /b 0
if /i "%DP%"=="%SUH%\mods" exit /b 0
if /i "%DP%"=="%LOCALAPPDATA%\Suspect" exit /b 0
if exist "%DP%\*" goto is_suspect_dir
if /i not "%~x1"==".exe" goto is_any_no
set "DN=%~n1"
if not "%DN:suspect=%"=="%DN%" exit /b 0
goto is_any_no
:is_suspect_dir
if not exist "%DP%\*suspect*.exe" goto is_any_no
call :other_in "%%DP%%" && goto is_any_no
exit /b 0
:is_any_no
set "ANYC="
exit /b 1
rem Another emulator's program in folder %1 as well: that one is meant (a folder full of downloads, say).
:other_in
for %%X in (darner.exe victory.exe foxhound.exe OceanDrive.exe vodka.exe vodka-continued.exe tequila.exe victory-amd.exe larp.exe larp-launcher.exe MiniXS.exe bandaid.exe Shadder.exe Nerr.exe "Nerr Launcher.exe" "DarlingLucia Launcher.exe" bin\larp.exe) do if exist "%~1\%%~X" exit /b 0
exit /b 1
rem Suspect used on this PC?
:suspect_found
if defined SU_BAD exit /b 0
for %%X in (launcher versions data native) do if exist "%SUH%\%%X\*" call :add_cand "%%SUH%%\mods" & exit /b 0
if exist "%SUH%\mods\Aerosine.asi" call :add_cand "%%SUH%%\mods"
exit /b 0

rem ---- Leila ----------------------------------------------------------------------------------------
rem Leila (tshadofr/Leila, one leila.exe, 0.15.5) loads the .dll and .asi files of three mods folders itself, ViceHook.dll
rem first: engines\mods in its folder, the running engine's own, and %LOCALAPPDATA%\Leila\mods, wherever its folder is. A file
rem name it has already loaded is skipped. Aerosine goes in the last one, which no update of Leila touches; an Aerosine in
rem one of the first two is the one that runs, so it is updated where it is. Aerosine's menu is F3 there (Leila has F1, F4
rem to F9). Read in 2.4.1's source, 2026-12-29.
:install_leila
set "REC=Leila|any|leila"
call :wait_closed leila.exe
if "%RC%"=="1" exit /b 1
for %%I in ("%LEM%\..") do set "KS_LH=%%~fI"
call :install_mods "%%LEM%%" "Leila" "%%KS_LH%%" "F3 (Leila keeps F1 and F4 to F9 for its own keys)"
if "%RC%"=="1" exit /b 1
call :switched_off "%%LEM%%"
if "%RC%"=="1" exit /b 1
set "KS_LCFG=%APPDATA%\Leila\config.json"
set "KS_LI=%KS_LH%"
if exist "%KS_LCFG%" for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "try { $d=[string](ConvertFrom-Json ([IO.File]::ReadAllText($env:KS_LCFG))).installDir; if ($d -and [IO.Directory]::Exists($d)) { $e=[Console]::OutputEncoding; if ($e.GetString($e.GetBytes($d)) -ceq $d) { [IO.Path]::GetFullPath($d).TrimEnd([char]92) } } } catch { }" 2^>nul') do set "KS_LI=%%P"
set "KS_F=%KS_LI%\engines\mods" & call :leila_other "%%KS_F%%"
for /d %%E in ("%KS_LI%\engines\*") do set "KS_F=%%~fE\mods" & call :leila_other "%%KS_F%%"
if "%RC%"=="1" exit /b 1
exit /b 0
:leila_other
if "%RC%"=="1" exit /b 1
if not exist "%~1\Aerosine.asi" exit /b 0
set "REC=Leila|vd|%~f1"
call :install_mods "%%~1" "Leila, the copy that was there (Leila loads this one first)" "%%~1\.." ""
exit /b
rem ---- Is %1 Leila? (the word leila, leila.exe, the folder with it, or %LOCALAPPDATA%\Leila or its mods folder) ----------
:is_leila
if "%~1"=="" exit /b 1
set "ANYC=%LEM%"
if /i "%~1"=="leila" exit /b 0
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if /i "%DP%"=="%LEM%" exit /b 0
if /i "%DP%"=="%LOCALAPPDATA%\Leila" exit /b 0
if exist "%DP%\*" goto is_leila_dir
if /i not "%~x1"==".exe" goto is_any_no
set "DN=%~n1"
if not "%DN:leila=%"=="%DN%" exit /b 0
goto is_any_no
:is_leila_dir
if not exist "%DP%\*leila*.exe" goto is_any_no
call :other_in "%%DP%%" && goto is_any_no
exit /b 0
rem Leila used on this PC? It makes its settings file when it first starts.
:leila_found
if exist "%APPDATA%\Leila\config.json" call :add_cand "%%LEM%%" & exit /b 0
if exist "%LOCALAPPDATA%\Leila\engines\*" call :add_cand "%%LEM%%" & exit /b 0
if exist "%LEM%\Aerosine.asi" call :add_cand "%%LEM%%"
exit /b 0

rem ---- Launchers with a mods folder of their own in %LOCALAPPDATA% (0.15.5) ------------------------------
rem clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve load the .dll and .asi files of three folders themselves, in this order:
rem mods in the folder above their program, mods beside it, and %LOCALAPPDATA%\<theirs>\mods, a file name only once. No loader,
rem no setting. Aerosine goes in the last one, which none of their updates touches; a copy in one of the first two is the one
rem that runs, so it's updated where it is (:own_seen). Read in their source, 2026-12-29 (mods.rs of each).
rem OW: the word for install.bat, ON: its name, OF: its folder, OP: its programs, OY: Aerosine's menu key there.
:own_row
set "OW=%~1"
if "%OW%"=="clancy" set "ON=clancy-larp" & set "OF=clancy" & set "OP=clancy.exe clancy-native.exe clancy-game.exe" & set "OY=F4, or F6 in its native version (the other F keys are its own)"
if "%OW%"=="mandy" set "ON=Mandy" & set "OF=leonida" & set "OP=leonida.exe leonida-native.exe leonida-native-game.exe" & set "OY=F2 (Mandy keeps F1 and F3 to F8 for its own keys)"
if "%OW%"=="vcrr" set "ON=vcrr" & set "OF=vcrr" & set "OP=vcrr.exe" & set "OY=F4 (vcrr keeps F5 to F10 for its own keys)"
if "%OW%"=="kestrel" set "ON=Kestrel Next" & set "OF=kestrel-next" & set "OP=kestrel-next.exe" & set "OY=F4 (Kestrel Next keeps F5 to F10 for its own keys)"
if "%OW%"=="revive" set "ON=ReVIve" & set "OF=VictoryX" & set "OP=revive-runtime.exe" & set "OY=F4 (ReVIve keeps F5 to F10 for its own keys)"
set "ANYC=%LOCALAPPDATA%\%OF%\mods"
exit /b 0
:own_kind
for %%W in (clancy mandy vcrr kestrel revive) do call :own_row %%W & call :own_same && exit /b 0
set "OW="
exit /b 1
:own_same
if /i not "%KS_OP%"=="%ANYC%" exit /b 1
set "KIND=%ON%"
exit /b 0
:install_own
set "REC=%ON%|any|%OW%"
call :wait_closed %OP%
if "%RC%"=="1" exit /b 1
call :install_mods "%%ANYC%%" "%%ON%%" "%%ANYC%%\.." "%%OY%%"
if "%RC%"=="1" exit /b 1
call :switched_off "%%ANYC%%"
if "%RC%"=="1" exit /b 1
set /a KS_J=0
:install_own_next
set /a KS_J+=1
if %KS_J% GTR %NSH% exit /b 0
call set "KS_F=%%SH%KS_J%%%"
call set "KS_SW=%%SHW%KS_J%%%"
if not "%KS_SW%"=="%OW%" goto install_own_next
set "REC="
call :install_mods "%%KS_F%%" "%%ON%%, the copy that was there (%%ON%% loads this one first)" "%%KS_F%%\.." ""
if "%RC%"=="1" exit /b 1
goto install_own_next
rem ---- Is %1 one of them? (its word, a program of its, the folder with one, or its mods folder) ---------------------------
:is_own
if "%~1"=="" exit /b 1
for %%W in (clancy mandy vcrr kestrel revive) do if /i "%~1"=="%%W" call :own_row %%W & exit /b 0
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
set "KS_OP=%DP%"
call :own_kind && exit /b 0
set "KS_OP=%DP%\mods"
call :own_kind && exit /b 0
if exist "%DP%\*" goto is_own_dir
set "DN=%~n1"
for %%I in ("%DP%") do set "DP=%%~dpI."
if /i "%~x1"==".exe" goto is_own_name
if /i "%~x1"==".cmd" goto is_own_name
goto is_own_no
:is_own_name
if /i "%DN:~0,6%"=="clancy" call :own_row clancy & goto is_own_yes
if /i "%DN:~0,5%"=="mandy" call :own_row mandy & goto is_own_yes
if /i "%DN:~0,7%"=="leonida" call :own_row mandy & goto is_own_yes
if /i "%DN:~0,4%"=="vcrr" call :own_row vcrr & goto is_own_yes
if /i "%DN:~0,7%"=="kestrel" call :own_row kestrel & goto is_own_yes
if /i "%DN%"=="start-kestrel-next" call :own_row kestrel & goto is_own_yes
if /i "%DN:~0,6%"=="revive" call :own_row revive & goto is_own_yes
:is_own_no
set "ANYC="
set "OW="
exit /b 1
:is_own_dir
call :other_in "%%DP%%" && goto is_own_no
set "DN="
for %%X in ("%DP%\clancy*.exe" "%DP%\bin\clancy*.exe" "%DP%\mandy*.exe" "%DP%\leonida*.exe" "%DP%\vcrr*.exe" "%DP%\bin\vcrr*.exe" "%DP%\kestrel*.exe" "%DP%\start-kestrel-next.cmd" "%DP%\revive*.exe") do if exist "%%~X" set "DN=%%~nX"
if not defined DN goto is_own_no
goto is_own_name
:is_own_yes
for %%I in ("%DP%") do set "DP=%%~fI"
set "KS_OW=%OW%"
call :own_copies "%%DP%%"
call :own_copies "%%DP%%\bin"
call :own_row %KS_OW%
exit /b 0
rem Its program in %1: an Aerosine in mods there or in the folder above?
:own_copies
for %%M in ("%~1\mods" "%~1\..\mods") do if exist "%%~fM\Aerosine.asi" set "KS_F=%%~fM" & call :own_copy
exit /b 0
:own_copy
if /i "%KS_F%"=="%ANYC%" exit /b 0
set /a KS_J=0
:own_copy_next
set /a KS_J+=1
if %KS_J% GTR %NSH% goto own_copy_new
call set "KS_SW=%%SH%KS_J%%%"
if /i "%KS_SW%"=="%KS_F%" exit /b 0
goto own_copy_next
:own_copy_new
set /a NSH+=1
set "SH%NSH%=%KS_F%"
set "SHW%NSH%=%OW%"
exit /b 0
rem Found on this PC: by its folder in %LOCALAPPDATA%, or (:own_seen, from :scan) by its program in %1.
:own_found
for %%W in (clancy mandy vcrr kestrel revive) do call :own_row %%W & call :own_found_one
set "OW="
exit /b 0
:own_found_one
if exist "%LOCALAPPDATA%\%OF%\*" call :add_cand "%%ANYC%%"
exit /b 0
:own_seen
set "KS_OS=%~1"
if exist "%~1\clancy.exe" call :own_seen_one clancy
if exist "%~1\leonida.exe" call :own_seen_one mandy
if exist "%~1\vcrr.exe" call :own_seen_one vcrr
if exist "%~1\kestrel-next.exe" call :own_seen_one kestrel
if exist "%~1\revive-runtime.exe" call :own_seen_one revive
set "OW="
exit /b 0
rem (Not in a FOR: a %%A there would take the A of "%%ANYC%%".)
:own_seen_one
call :own_row %1
call :own_copies "%%KS_OS%%"
call :add_cand "%%ANYC%%"
exit /b 0

rem ---- Any other launcher (0.15.5) ------------------------------------------------------------------
rem There are dozens of small forks. One we don't know by name gets Aerosine only when it's shown to this window, and only
rem when its program has both xinput1_4.dll (our loader starts as that file, beside the program) and xgameruntime (the Xbox
rem runtime it stands in for; a launcher window has no such thing) in it. That tells the engines of all 22 programs looked at
rem on 2026-12-29 from their launchers. OTH: the program's folder, OTHX: its name.
:is_other
set "OTH="
set "OTHX="
if "%~1"=="" exit /b 1
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if not exist "%DP%\*" exit /b 1
for %%D in ("%DP%" "%DP%\bin" "%DP%\engine") do if not defined OTH for %%E in ("%%~D\*.exe") do if not defined OTH set "KS_F=%%~fE" & call :other_test
if not defined OTH exit /b 1
exit /b 0
:other_test
findstr /i /m /l /c:"xinput1_4.dll" "%KS_F%" >nul 2>&1 || exit /b 0
findstr /i /m /l /c:"xgameruntime" "%KS_F%" >nul 2>&1 || exit /b 0
for %%I in ("%KS_F%") do set "OTHX=%%~nxI" & set "OTH=%%~dpI"
if "%OTH:~-1%"=="\" set "OTH=%OTH:~0,-1%"
exit /b 0
:install_other
set "R=%OTH%"
set "LD=%R%\xinput1_4.dll"
set "REC=%OTHX:~0,-4%|larp|%R%"
rem The loader looks in the mods folder above its program's folder first, then beside the program.
set "KS_OM=%R%\mods"
for %%I in ("%R%") do if /i "%%~nxI"=="bin" set "KS_OM=%R%\..\mods"
if exist "%R%\..\mods\ViceHook.dll" set "KS_OM=%R%\..\mods"
for %%I in ("%KS_OM%") do set "KS_OM=%%~fI"
call :wait_closed "%%OTHX%%"
if "%RC%"=="1" exit /b 1
call :in_use "%%LD%%" && goto iv_in_use
if not exist "%LD%" goto io_go
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 && goto io_go
if exist "%KS_OM%\ViceHookLoader.log" goto io_go
if exist "%KS_OM%\ViceHook.dll" goto io_go
echo.
echo  "%R%"
echo    xinput1_4.dll is already there and it isn't ViceHook's loader (another mod's?).
echo    Aerosine needs that file. If you go on, the old one is saved in the Aerosine-backup folder.
if exist "%R%\vise_core.dll" echo    It's probably VISE's: VISE's mods don't work while Aerosine's is there.
if defined YES goto io_go
choice /c YN /n /m "    Replace it? (Y/N) "
if errorlevel 2 goto iv_skipped
:io_go
call :install_mods "%%KS_OM%%" "%%OTHX%%" "%%R%%" "the key that the message at the start names (Settings, Hotkeys changes it)"
if "%RC%"=="1" exit /b 1
call :save_file "%%LD%%" "%%SRC%%\bin\xinput1_4.dll"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
echo    Installed: xinput1_4.dll beside %OTHX%, which starts Aerosine.
echo    No message in game? Look for ViceHookLoader.log in that mods folder: without one, this launcher doesn't load it.
exit /b 0

rem ---- DarlingLucia ----------------------------------------------------------------------------------
rem DarlingLucia (Praisser/DarlingLucia, a fork of larp, 0.15.0) loads the .dll and .asi files in its Mods folder itself:
rem no loader. Portable (portable.txt beside DarlingLucia Launcher.exe): everything is in its Data folder. Installed:
rem %LOCALAPPDATA%\DarlingLucia. "dataDir" in launcher-settings.json there can move Mods. Mods load only with
rem "allowNativeMods": true in that file, which its window has no switch for. It has a mod menu of its own (F4, Insert) and
rem keeps F1, F3 to F8, F10 and F12: Aerosine's menu is F9 there. Read in 2.5.1 and 2.5.2's source, 2026-12-24.
rem %1 DarlingLucia's folder, as :is_lucia set it
:install_lucia
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
set "REC=DarlingLucia|any|%R%"
call :wait_closed "DarlingLucia Launcher.exe" DarlingLucia.exe victory.exe
if "%RC%"=="1" exit /b 1
call :lucia_paths "%%R%%"
if defined LBAD goto il_bad_path
call :install_mods "%%L_MODS%%" "DarlingLucia" "%%L_DATA%%" "F9 (DarlingLucia keeps F1, F3 to F8, F10, F12 and Insert for its own keys)"
if "%RC%"=="1" exit /b 1
if exist "%R%\bin\xinput1_4.dll" if exist "%SRC%\bin\xinput1_4.dll" fc /b "%SRC%\bin\xinput1_4.dll" "%R%\bin\xinput1_4.dll" >nul 2>&1 && echo    Note: there's a copy of the larp loader (bin\xinput1_4.dll) in DarlingLucia's folder. It doesn't need it: you can delete it.
rem Switched off on its Add-ons page: the file is there as <name>.disabled. This install switches it on again.
for %%F in ("%L_MODS%\Aerosine.asi.disabled" "%L_MODS%\ViceHook.dll.disabled") do if exist "%%~F" set "KS_F=%%~F" & call :to_backup "%%KS_F%%" "a switched-off copy"
if "%RC%"=="1" exit /b 1
rem 0 on already, 10 switched on, 2 no settings file yet, 3 the file isn't one it would take, 5 a change of its own is waiting.
set "KS_LSET=%L_DATA%\launcher-settings.json"
set "KS_LBK=%BK%\launcher-settings.json"
powershell -NoProfile -NonInteractive -Command "try { $f=$env:KS_LSET; if (-not (Test-Path -LiteralPath $f)) { exit 2 }; if (Test-Path -LiteralPath (Join-Path (Split-Path -Parent $f) 'launcher-settings.pending')) { exit 5 }; Add-Type -AssemblyName System.Web.Extensions; $s=New-Object System.Web.Script.Serialization.JavaScriptSerializer; $s.MaxJsonLength=[int]::MaxValue; $t=[IO.File]::ReadAllText($f); try { $j=$s.DeserializeObject($t) } catch { exit 3 }; if ($j -isnot [Collections.IDictionary] -or $j['allowNativeMods'] -isnot [bool]) { exit 3 }; if ($j['allowNativeMods']) { exit 0 }; $r=New-Object Text.RegularExpressions.Regex '(\x22allowNativeMods\x22\s*:\s*)false'; if ($r.Matches($t).Count -ne 1) { exit 3 }; $n=$r.Replace($t,'${1}true'); $k=$s.DeserializeObject($n); if ($k['allowNativeMods'] -ne $true) { exit 3 }; New-Item -ItemType Directory -Force -Path (Split-Path -Parent $env:KS_LBK) | Out-Null; [IO.File]::Copy($f,$env:KS_LBK,$true); [IO.File]::WriteAllText($f,$n,(New-Object Text.UTF8Encoding($false))); exit 10 } catch { exit 1 }"
set "LRC=%ERRORLEVEL%"
if "%LRC%"=="0" echo    DarlingLucia's mods are on ("allowNativeMods" in its settings).
if "%LRC%"=="10" echo    Switched DarlingLucia's mods on: "allowNativeMods" in "%KS_LSET%" (old file: "%KS_LBK%").
if "%LRC%"=="0" exit /b 0
if "%LRC%"=="10" exit /b 0
set "MORE=1"
echo.
if "%LRC%"=="2" echo    ONE MORE STEP: start DarlingLucia Launcher once and wait for "Profile switched to AUTO". Close it, then
if "%LRC%"=="5" echo    ONE MORE STEP: DarlingLucia is saving a change of its own. Start DarlingLucia Launcher, close it, then
if "%LRC%"=="2" echo    run install.bat again: it switches mods on in the settings file DarlingLucia makes then.
if "%LRC%"=="5" echo    run install.bat again: it switches mods on in its settings.
if "%LRC%"=="2" exit /b 0
if "%LRC%"=="5" exit /b 0
echo    ONE MORE STEP: DarlingLucia's settings file couldn't be changed (read-only or damaged?):
echo      "%KS_LSET%"
echo    With DarlingLucia closed, open it in Notepad, change "allowNativeMods": false to true and save.
exit /b 0
:il_bad_path
echo.
echo  DarlingLucia's data folder has letters in its name that this window can't pass on, so nothing was installed. Copy
echo  everything in this zip's mods folder into the Mods folder there yourself, then set "allowNativeMods" to true in
echo    "%L_DATA%\launcher-settings.json"
set "RC=1"
exit /b 1

rem ---- VIctory Bogdy (its folder has victory-amd.exe; built on Vodka now) loads .dll and .asi from its own mods folder,
rem      with no loader and no setting. It has a menu of its own (Bogdy Menu, F2), chosen in its launcher: only one of the two
rem      should be on. Its launcher leaves files it didn't put there alone and brings them to its next version. Read in
rem      v3.1.1 and launcher 2.5.0, 2026-12-24; not played. ------------------------------------------------------------
:is_bogdy
if "%~1"=="" exit /b 1
if not exist "%~1" exit /b 1
call :other_exe "%%~1" && exit /b 1
if /i "%~nx1"=="victory.exe" exit /b 1
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if not exist "%DP%\*" for %%I in ("%DP%") do set "DP=%%~dpI."
for %%I in ("%DP%") do set "DP=%%~fI"
if exist "%DP%\victory-amd.exe" goto is_bogdy_yes
for %%I in ("%DP%") do if /i not "%%~nxI"=="mods" exit /b 1
for %%I in ("%DP%\..") do set "DP=%%~fI"
if not exist "%DP%\victory-amd.exe" exit /b 1
:is_bogdy_yes
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
set "ANYC=%DP%"
exit /b 0
:install_bogdy
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
call :wait_closed victory-amd.exe
if "%RC%"=="1" exit /b 1
set "REC=VIctory Bogdy|any|%R%"
call :install_mods "%%R%%\mods" "VIctory Bogdy" "%%R%%" "F4 (Bogdy keeps F5 to F10, and F2 for its own menu)"
if "%RC%"=="1" exit /b 1
if exist "%R%\mods\BogdyMenu.asi" echo    Note: in Bogdy's launcher set its menu to Off. Bogdy Menu and Aerosine shouldn't both be on.
exit /b 0

rem ---- Is %1 another emulator's .exe? Dragged in, that one is meant, even with this one in the same folder. ------------
:other_exe
if exist "%~1\*" exit /b 1
for %%X in (darner.exe foxhound.exe OceanDrive.exe vodka.exe vodka-launcher.exe vodka-continued.exe tequila.exe larp.exe larp-launcher.exe MiniXS.exe bandaid.exe Shadder.exe Nerr.exe "Nerr Launcher.exe" Coroq.exe Suspect-Launcher.exe leila.exe clancy.exe "Clancy Launcher.exe" Mandy.exe mandy-launcher.exe leonida.exe vcrr.exe kestrel-next.exe revive.exe) do if /i "%~nx1"=="%%~X" exit /b 0
exit /b 1

rem ---- Is %1 DarlingLucia? Its folder, a file in it, its bin, Data or Data\Mods, or %LOCALAPPDATA%\DarlingLucia. Sets ANYC:
rem      the portable copy's folder, or %LOCALAPPDATA%\DarlingLucia for an installed one, wherever its program is. --------
:is_lucia
if "%~1"=="" exit /b 1
if not exist "%~1" exit /b 1
call :other_exe "%%~1" && exit /b 1
set "DP=%~f1"
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
if not exist "%DP%\*" for %%I in ("%DP%") do set "DP=%%~dpI."
for %%I in ("%DP%") do set "DP=%%~fI"
if /i "%DP%"=="%LOCALAPPDATA%\DarlingLucia" goto is_lucia_installed
if /i "%DP%"=="%LOCALAPPDATA%\DarlingLucia\Mods" goto is_lucia_installed
if exist "%DP%\DarlingLucia Launcher.exe" goto is_lucia_yes
rem Only its own bin, Data and Data\Mods: another game's folder may be beside the launcher.
for %%I in ("%DP%") do set "DN=%%~nxI"
if /i "%DN%"=="Mods" for %%I in ("%DP%\..") do set "DP=%%~fI"
for %%I in ("%DP%") do if /i "%DN%"=="Mods" set "DN=%%~nxI"
if /i not "%DN%"=="Data" if /i not "%DN%"=="bin" exit /b 1
for %%I in ("%DP%\..") do set "DP=%%~fI"
if not exist "%DP%\DarlingLucia Launcher.exe" exit /b 1
:is_lucia_yes
if not exist "%DP%\portable.txt" goto is_lucia_installed
if "%DP:~-1%"=="\" set "DP=%DP:~0,-1%"
set "ANYC=%DP%"
exit /b 0
:is_lucia_installed
set "ANYC=%LOCALAPPDATA%\DarlingLucia"
exit /b 0
:add_any
call :add_cand "%%ANYC%%"
exit /b 0

rem ---- Where DarlingLucia %1 (as :is_lucia set it) keeps its settings (L_DATA) and its mods (L_MODS) ---------------------
:lucia_paths
set "L_DATA=%~f1"
if exist "%~1\portable.txt" set "L_DATA=%~f1\Data"
set "L_MODS=%L_DATA%\Mods"
set "LBAD="
if not exist "%L_DATA%\launcher-settings.json" exit /b 0
set "KS_LSET=%L_DATA%\launcher-settings.json"
set "KS_LROOT=%~f1"
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "try { Add-Type -AssemblyName System.Web.Extensions; $s=New-Object System.Web.Script.Serialization.JavaScriptSerializer; $s.MaxJsonLength=[int]::MaxValue; $d=[string]$s.DeserializeObject([IO.File]::ReadAllText($env:KS_LSET))['dataDir']; if ($d) { if (-not [IO.Path]::IsPathRooted($d)) { $d=Join-Path $env:KS_LROOT $d }; $d=[IO.Path]::GetFullPath($d).TrimEnd('\'); $e=[Console]::OutputEncoding; if ($e.GetString($e.GetBytes($d)) -cne $d) { '?' } else { $d } } } catch { }" 2^>nul') do set "L_MODS=%%P\Mods"
rem Letters this window's code page doesn't have: the path can't be passed on.
if "%L_MODS%"=="?\Mods" set "LBAD=1"
exit /b 0

rem ---- DarlingLucia on this PC? An installed one's folder, and one running now. ------------------------------------------
:lucia_found
if exist "%LOCALAPPDATA%\DarlingLucia\launcher-settings.json" call :add_cand "%%LOCALAPPDATA%%\DarlingLucia"
if exist "%LOCALAPPDATA%\Aerosine\installs.txt" for /f "usebackq tokens=1,3 delims=|" %%A in ("%LOCALAPPDATA%\Aerosine\installs.txt") do if "%%A"=="DarlingLucia" set "KS_L=%%B" & call :lucia_one "%%KS_L%%"
if defined AEROSINE_LARP_SEARCH exit /b 0
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "(Get-Process -Name 'DarlingLucia*' -ErrorAction SilentlyContinue).Path" 2^>nul') do set "KS_L=%%P" & call :lucia_one "%%KS_L%%"
exit /b 0
:lucia_one
call :is_lucia "%%KS_L%%" && call :add_any
exit /b 0
rem In the VIctory / darner zip: a portable DarlingLucia on the Desktop, in Downloads, Documents or Games (two folders down).
:lucia_scan
set "ONLY_LUCIA=1"
for %%R in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "%USERPROFILE%\Documents" "%USERPROFILE%\Games") do if exist "%%~R\*" set "KS_R=%%~R" & call :scan "%%KS_R%%" 2
if defined OneDrive for %%R in ("%OneDrive%\Desktop" "%OneDrive%\Documents") do if exist "%%~R\*" set "KS_R=%%~R" & call :scan "%%KS_R%%" 2
set "ONLY_LUCIA="
exit /b 0

rem ---- MiniXS ---------------------------------------------------------------------------------------
rem MiniXS is a fork of larp (MiniXS.exe, usually beside the game's own files). Unlike larp it loads the mods in
rem %LOCALAPPDATA%\larp\mods itself (as VIctory does with victory\mods), so it needs no xinput1_4.dll loader: only
rem ViceHook.dll, Aerosine.asi and the Aerosine folder go there. Aerosine runs as larp under it (menu on F4: F5 is MiniXS's force on-foot).
rem (larp keeps its cache and settings in %LOCALAPPDATA%\larp too. LarpCity, larp-amd, larp-more-better and bandaid also read a
rem mods folder there, after their own: a file of the same name in theirs wins, so Aerosine still runs once.)
:install_minixs
set "REC=MiniXS|any|minixs"
call :wait_closed MiniXS.exe
if "%RC%"=="1" exit /b 1
call :install_mods "%%LOCALAPPDATA%%\larp\mods" "MiniXS" "%%LOCALAPPDATA%%\larp" "F4 (MiniXS keeps F1, F3, F5 to F8, F10 and F12 for its own keys)"
if "%RC%"=="1" exit /b 1
rem A loader left beside MiniXS.exe (copied there from the larp zip) would load ViceHook a second time if the folder
rem above it had mods\ViceHook.dll; MiniXS doesn't need it.
if defined MINIXS_EXE_DIR if exist "%MINIXS_EXE_DIR%\xinput1_4.dll" fc /b "%SRC%\bin\xinput1_4.dll" "%MINIXS_EXE_DIR%\xinput1_4.dll" >nul 2>&1 && echo    Note: there's a copy of the larp loader (xinput1_4.dll) beside MiniXS.exe. MiniXS doesn't need it: you can delete it.
exit /b 0

rem ---- Is %1 MiniXS? (the word minixs, MiniXS.exe or its folder, or %LOCALAPPDATA%\larp or larp\mods) ------------
:is_minixs
set "MINIXS_EXE_DIR="
if "%~1"=="" exit /b 1
if /i "%~1"=="minixs" exit /b 0
if /i "%~nx1"=="MiniXS.exe" set "MINIXS_EXE_DIR=%~dp1" & exit /b 0
if exist "%~f1\MiniXS.exe" set "MINIXS_EXE_DIR=%~f1" & exit /b 0
if /i "%~f1"=="%LOCALAPPDATA%\larp\mods" exit /b 0
if /i "%~f1"=="%LOCALAPPDATA%\larp" exit /b 0
exit /b 1

rem ---- MiniXS used on this PC? It makes %LOCALAPPDATA%\larp\mods (larp doesn't); or MiniXS runs now. Adds its
rem      mods folder to the list. ---------------------------------------------------------------------------
:minixs_found
if exist "%LOCALAPPDATA%\larp\mods\*" call :add_cand "%%LOCALAPPDATA%%\larp\mods" & exit /b 0
if defined AEROSINE_LARP_SEARCH exit /b 0
tasklist /nh /fi "imagename eq MiniXS.exe" 2>nul | find /i "MiniXS.exe" >nul && call :add_cand "%%LOCALAPPDATA%%\larp\mods"
exit /b 0

rem ---- Is %1 Vodka's folder (or vodka.exe, or a folder with bin\vodka.exe)? Sets VODKA_DIR to the folder
rem      with vodka.exe in it. An older Vodka runs as larp.exe beside vodka-launcher.exe. -------------
:is_vodka
if "%~1"=="" exit /b 1
set "VP=%~f1"
if "%VP:~-1%"=="\" set "VP=%VP:~0,-1%"
if exist "%VP%\*" goto is_vodka_dir
rem A file: vodka.exe itself (dragged onto the window). Vodka Continued and Tequila are forks laid out the same.
rem Their launchers beside them too (0.15.5: update.bat asks with /which, and a launcher dragged onto it was not known).
set "VP="
for %%X in (vodka vodka-continued tequila) do for %%Y in (%%X %%X-launcher) do if /i "%~nx1"=="%%Y.exe" set "VP=1"
if not defined VP exit /b 1
set "VP=%~dp1"
set "VP=%VP:~0,-1%"
:is_vodka_dir
rem Tequila's native version runs from its native folder, as a tequila.exe of its own; its mods are the ones beside the
rem tequila.exe above it (0.15.5, Tequila's docs/mods.md and docs/native-version.md, 0.8.1).
if /i "%VP:~-7%"=="\native" if exist "%VP%\..\tequila.exe" set "VP=%VP:~0,-7%"
if exist "%VP%\vodka.exe" goto is_vodka_yes
if exist "%VP%\vodka-continued.exe" goto is_vodka_yes
if exist "%VP%\tequila.exe" goto is_vodka_yes
if exist "%VP%\larp.exe" if exist "%VP%\vodka-launcher.exe" goto is_vodka_yes
if not exist "%VP%\bin\vodka.exe" exit /b 1
set "VP=%VP%\bin"
:is_vodka_yes
set "VODKA_DIR=%VP%"
exit /b 0

rem ---- Add the Vodka folder :is_vodka just found to the list ----------------------------------------
:add_vodka
call :add_cand "%%VODKA_DIR%%"
exit /b 0

rem ---- The folder Vodka's launcher plays from (launcher-config.json: paths.larpExe) ------------------
:vodka_launcher_config
if defined AEROSINE_LARP_SEARCH exit /b 0
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "foreach ($f in @((Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json'), (Join-Path $env:APPDATA 'app.vglalala.vodka-rdna\launcher-config.json'), (Join-Path $env:APPDATA 'app.tequila.launcher\launcher-config.json'), 'F:\UserData\larp-launcher\launcher-config.json')) { if (Test-Path -LiteralPath $f) { try { (Get-Content -Raw -LiteralPath $f | ConvertFrom-Json).paths.larpExe } catch {} } }" 2^>nul') do set "KS_EXE=%%P" & call :vodka_from_exe "%%KS_EXE%%"
exit /b 0
:vodka_from_dir
call :is_vodka "%%~1" && call :add_vodka
exit /b 0
:vodka_from_exe
if "%~1"=="" exit /b 0
set "KS_DIR=%~dp1."
call :is_vodka "%%KS_DIR%%" && call :add_vodka
exit /b 0

rem ---- Vodka (or its launcher) running now? Its path names its folder. ------------------------------
:vodka_running
if defined AEROSINE_LARP_SEARCH exit /b 0
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "(Get-Process -Name 'vodka*','tequila*','larp*' -ErrorAction SilentlyContinue).Path" 2^>nul') do set "KS_EXE=%%P" & call :vodka_from_exe "%%KS_EXE%%"
exit /b 0

rem ---- The Vodka folder used last time --------------------------------------------------------------
:vodka_remembered
call :vodka_remembered_in "%%LOCALAPPDATA%%\Aerosine\installer-vodka-folder.txt"
call :vodka_remembered_in "%%LOCALAPPDATA%%\Aerosine\installer-vodka-rdna-folder.txt"
call :vodka_remembered_in "%%LOCALAPPDATA%%\Aerosine\installer-vodka-continued-folder.txt"
call :vodka_remembered_in "%%LOCALAPPDATA%%\Aerosine\installer-tequila-folder.txt"
rem Where the Americas Launcher installs Vodka and Vodka Continued (its notes, 3.5.12).
for %%V in (vodka vodka-continued tequila) do if exist "%LOCALAPPDATA%\%%V\*" set "KS_DIR=%LOCALAPPDATA%\%%V" & call :vodka_from_dir "%%KS_DIR%%"
exit /b 0
:vodka_remembered_in
set "MEMO=%~1"
if not exist "%MEMO%" exit /b 0
set "M="
set /p M=<"%MEMO%"
if not defined M exit /b 0
set "M=%M:"=%"
if not defined M exit /b 0
call :is_vodka "%%M%%" && call :add_vodka
exit /b 0

rem ---- Add the folder :is_bandaid just found (BANDAID_DIR is read here, after :is_bandaid set it) -----------
:add_bandaid
call :add_cand "%%BANDAID_DIR%%"
exit /b 0

rem ---- Add the larp folder :is_larp just found to the list (LARP is read here, after :is_larp set it) --
:add_larp
call :add_cand "%%LARP%%"
exit /b 0

rem ---- Add a larp folder to the list, once ---------------------------------------------------------
:add_cand
if "%~1"=="" exit /b 0
set "NEW=%~f1"
if "%NEW:~-1%"=="\" set "NEW=%NEW:~0,-1%"
set /a I=0
:add_cand_loop
set /a I+=1
if %I% GTR %NC% goto add_cand_new
call set "OLD=%%CAND%I%%%"
if /i "%OLD%"=="%NEW%" exit /b 0
goto add_cand_loop
:add_cand_new
set /a NC+=1
set "CAND%NC%=%NEW%"
exit /b 0

rem ---- %1 names a variable holding a path: a file (a launcher, an .exe, a .cmd dragged in) becomes the folder it is
rem      in; a folder or anything else stays as it is. ------------------------------------------------------------
:file_dir
call set "FD=%%%~1%%"
if not defined FD exit /b 0
if not exist "%FD%" exit /b 0
if exist "%FD%\*" exit /b 0
for %%I in ("%FD%") do set "FD=%%~dpI"
if "%FD:~-1%"=="\" set "FD=%FD:~0,-1%"
set "%~1=%FD%"
exit /b 0

rem ---- larp, a larp launcher (larp-dilih's larp-launcher.exe) or Nerr's launcher running now? Its path names its
rem      folder. ---------------------------------------------------------------------------------------------------
:larp_running
if defined AEROSINE_LARP_SEARCH exit /b 0
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "(Get-Process -Name 'larp*','bandaid*','Nerr*','Shadder*' -ErrorAction SilentlyContinue).Path" 2^>nul') do set "KS_EXE=%%P" & call :larp_running_one "%%KS_EXE%%"
exit /b 0
:larp_running_one
set "KS_DIR=%~dp1."
set "KS_X=%~1"
call :is_larp "%%KS_DIR%%" && call :add_larp && exit /b 0
call :is_shadder "%%KS_X%%" && call :add_shadder && exit /b 0
call :is_bandaid "%%KS_X%%" && call :add_bandaid
exit /b 0

rem ---- GIMZZY's build since V6 has a setup, which notes where it put it (read in V6, 2026-12-29; its folder before that name
rem      was NEVAR-Launcher). Its larp.exe loads our loader from bin, and its launcher turns that off in Safe Mode only. -----
:gimzzy_found
for %%N in (Gimzzy NEVAR) do if exist "%LOCALAPPDATA%\%%N-Launcher\install.txt" set "KS_GI=%LOCALAPPDATA%\%%N-Launcher\install.txt" & call :gimzzy_one
exit /b 0
:gimzzy_one
set "KS_G="
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "try { $d=[IO.File]::ReadAllText($env:KS_GI).Trim(); $e=[Console]::OutputEncoding; if ($d -and $e.GetString($e.GetBytes($d)) -ceq $d) { $d } } catch { }" 2^>nul') do set "KS_G=%%P"
if defined KS_G if exist "%KS_G%\bin\larp.exe" call :is_larp "%%KS_G%%" && call :add_larp
exit /b 0

rem ---- The larp folder used last time --------------------------------------------------------------
:larp_remembered
set "MEMO=%LOCALAPPDATA%\Aerosine\installer-larp-folder.txt"
if not exist "%MEMO%" exit /b 0
set "M="
set /p M=<"%MEMO%"
if not defined M exit /b 0
set "M=%M:"=%"
if not defined M exit /b 0
call :is_larp "%%M%%" && call :add_larp && exit /b 0
call :is_shadder "%%M%%" && call :add_shadder && exit /b 0
call :is_bandaid "%%M%%" && call :add_bandaid
exit /b 0

rem ---- Look for bin\larp.exe, larp-more-better 0.9's larp-launcher.exe, Nerr's runtime\bin\larp.exe, Vodka's vodka.exe, bandaid's target\release\bandaid.exe and SHADDER's engine: Desktop, Downloads, Documents, Games, your user folder, and the top
rem      three folder levels of every fixed drive (not Windows, Program Files, ProgramData or Users). ----
:larp_scan
if defined AEROSINE_LARP_SEARCH goto larp_scan_custom
for %%R in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "%USERPROFILE%\Documents" "%USERPROFILE%\Games") do if exist "%%~R\*" set "KS_R=%%~R" & call :scan "%%KS_R%%" 3
if defined OneDrive for %%R in ("%OneDrive%\Desktop" "%OneDrive%\Documents") do if exist "%%~R\*" set "KS_R=%%~R" & call :scan "%%KS_R%%" 3
if exist "%USERPROFILE%\*" call :scan "%%USERPROFILE%%" 1
set "ANY_DRIVE="
for /f "delims=" %%D in ('powershell -NoProfile -NonInteractive -Command "foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.DriveType -eq 'Fixed' -and $d.IsReady) { $d.Name } }" 2^>nul') do set "ANY_DRIVE=1" & call :scan "%%D" 3
if not defined ANY_DRIVE if exist "%SystemDrive%\*" call :scan "%%SystemDrive%%\" 3
exit /b 0
:larp_scan_custom
for %%R in ("%AEROSINE_LARP_SEARCH:;=" "%") do if exist "%%~R\*" set "KS_R=%%~R" & call :scan "%%KS_R%%" 3
exit /b 0

:scan
set "KS_S=%~1"
if defined ONLY_LUCIA goto scan_lucia
if exist "%~1\bin\larp*.exe" call :add_cand "%%KS_S%%"
if exist "%~1\larp-launcher.exe" call :is_lmb9 "%%KS_S%%" && call :add_cand "%%KS_S%%"
if exist "%~1\target\release\bandaid*.exe" call :add_cand "%%KS_S%%\target\release"
if exist "%~1\.larp-root" if exist "%~1\target\release\larp*.exe" call :add_cand "%%KS_S%%\target\release"
if exist "%~1\bandaid*.exe" call :add_cand "%%KS_S%%"
if exist "%~1\runtime\bin\larp*.exe" call :add_cand "%%KS_S%%\runtime"
if exist "%~1\runtime\bin\hustler_game.dll" if exist "%~1\Nerr.exe" call :add_cand "%%KS_S%%\runtime"
call :is_vodka "%%KS_S%%" && call :add_vodka
if exist "%~1\engine\shadder*.exe" call :add_cand "%%KS_S%%"
:scan_lucia
if exist "%~1\DarlingLucia Launcher.exe" call :is_lucia "%%KS_S%%" && call :add_any
if exist "%~1\victory-amd.exe" call :add_cand "%%KS_S%%"
for %%X in (clancy leonida vcrr kestrel-next revive-runtime) do if exist "%~1\%%X.exe" call :own_seen "%%KS_S%%"
if "%~2"=="0" exit /b 0
set /a SD=%~2-1
for /d %%S in ("%~1\*") do set "KS_SD=%%~fS" & call :scan_dir "%%KS_SD%%" %SD%
exit /b 0
:scan_dir
for %%X in (Windows "Program Files" "Program Files (x86)" ProgramData Users AppData "$Recycle.Bin" "System Volume Information" Recovery PerfLogs WinSxS node_modules Aerosine-backup target .git) do if /i "%~nx1"=="%%~X" exit /b 0
set "KS_SD=%~1"
call :scan "%%KS_SD%%" %~2
exit /b 0

rem ---- A second copy of Aerosine? (an .asi other than Aerosine.asi with Aerosine's code in it) --------
:check_asi
if /i "%~nx1"=="Aerosine.asi" exit /b 0
findstr /m /l /c:"Despawn Previous" "%~1" >nul 2>&1 || exit /b 0
set "IS="
findstr /m /l /c:"[Aerosine] " "%~1" >nul 2>&1 && set "IS=1"
rem Kerosene itself (Aerosine is its fork): both would open on F4 and hook the game twice.
findstr /m /l /c:"[Kerosene] " "%~1" >nul 2>&1 && set "IS=1"
findstr /m /l /c:"[ViceVI]" "%~1" >nul 2>&1 && set "IS=1"
if not defined IS exit /b 0
set "KS_F=%~1"
call :to_backup "%%KS_F%%" "a second copy of Aerosine"
exit /b 0

rem ---- A second copy of ViceHook? (a .dll other than ViceHook.dll with ViceHook's code in it) ---------
:check_dll
if /i "%~nx1"=="ViceHook.dll" exit /b 0
findstr /m /l /c:"no .asi plugins in the ViceHook folder" "%~1" >nul 2>&1 || exit /b 0
set "KS_F=%~1"
call :to_backup "%%KS_F%%" "a second copy of ViceHook"
exit /b 0

rem ---- A whole extracted Aerosine zip inside the mods folder: nothing loads from it ----------------
:stray_zip
if not exist "%~1\mods\Aerosine.asi" exit /b 0
if /i "%~f1"=="%SRC%" set "NOTE_SRC=1" & exit /b 0
echo    Note: "%~nx1" here is an extracted Aerosine zip. Nothing loads from it: you can delete it.
exit /b 0

rem ---- Move a file or folder into this install's backup folder --------------------------------------
:to_backup
call :make_backup || exit /b 1
set "DEST=%BK%\%~nx1"
if exist "%DEST%" set "DEST=%BK%\%~n1-%RANDOM%%~x1"
move /y "%~1" "%DEST%" >nul 2>&1 || goto to_backup_failed
echo    Moved %~2 out: "%~nx1"
set /a NMOVED+=1
exit /b 0
:to_backup_failed
echo    Couldn't move "%~1" (in use?). Close the game and run install.bat again.
set "RC=1"
exit /b 1

rem ---- Save a copy of a file about to be replaced (unless it's the same file) ---------------------
:save_file
if not exist "%~1" exit /b 0
rem Another size is another file: fc lists every byte that differs, which takes long for two versions of Aerosine.
set "SF=%~z1"
if "%SF%"=="%~z2" fc /b "%~1" "%~2" >nul 2>&1 && exit /b 0
call :make_backup || exit /b 1
copy /y "%~1" "%BK%\%~nx1" >nul 2>&1 && exit /b 0
echo    Couldn't save a copy of "%~1", so it wasn't replaced.
set "RC=1"
exit /b 1

:save_dir
call :make_backup || exit /b 1
xcopy /e /i /q /y "%~1" "%BK%\%~nx1" >nul 2>&1 && exit /b 0
echo    Couldn't save a copy of "%~1", so it wasn't replaced.
set "RC=1"
exit /b 1

:make_backup
if exist "%BK%\*" exit /b 0
mkdir "%BK%" 2>nul
if exist "%BK%\*" exit /b 0
echo    Couldn't make the backup folder "%BK%", so nothing here was changed.
set "RC=1"
exit /b 1

rem ---- Keep the newest 3 backups (only folders this installer named) --------------------------------
:prune
if not exist "%BK_ROOT%\*" exit /b 0
for /f "skip=3 delims=" %%D in ('dir /b /ad /o-n "%BK_ROOT%\20??-??-??_*" 2^>nul') do rd /s /q "%BK_ROOT%\%%D" 2>nul
exit /b 0

rem ---- Is a file in use? (errorlevel 0: yes) ------------------------------------------------------
:in_use
if not exist "%~1" exit /b 1
2>nul (>>"%~1" (call )) && exit /b 1
exit /b 0

rem ---- Wait until none of these programs runs -------------------------------------------------------
:wait_closed
set "IS_RUNNING="
if defined AEROSINE_TEST_CLOSED exit /b 0
for %%E in (%*) do tasklist /nh /fi "imagename eq %%~E" 2>nul | find /i "%%~E" >nul && set "IS_RUNNING=%%~E"
if not defined IS_RUNNING exit /b 0
echo.
echo  %IS_RUNNING% is running. Close the game first: its files can't be replaced while it runs.
if defined YES set "RC=1" & exit /b 1
echo  Close it, then press a key here to go on (or close this window to stop).
pause >nul
goto wait_closed
