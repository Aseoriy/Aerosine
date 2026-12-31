#!/usr/bin/env bash
# =================================================================================================
#  Aerosine {VERSION} - installer for Linux (Wine, Proton, Steam Deck)
#
#  Extract the zip, open a terminal in the extracted folder and run:  bash install.sh
#  The same zip has install.bat for Windows: both put the same files in the same places. On Linux every
#  layer (VIctory, foxhound, Ocean Drive, darner, larp and its forks) runs the game under Wine or Proton,
#  so Aerosine.asi and ViceHook.dll are the very files Windows uses; only the folders differ.
#
#  What it does, and nothing else:
#   - works only in this folder, your layer's folder and the Wine prefixes the layers run in: no root,
#     no internet;
#   - copies Aerosine.asi, ViceHook.dll and the Aerosine folder (from the larp zip also bin/xinput1_4.dll,
#     the small loader that starts ViceHook under larp; under Vodka and bandaid it goes beside the program
#     instead; MiniXS needs no loader: it loads %LOCALAPPDATA%\larp\mods in its Wine prefix itself);
#   - moves second copies of Aerosine or ViceHook out of the mods folder (an older Aerosine.asi kept
#     under another name, ViceVI.asi, "ViceHook - Copy.dll", ...);
#   - saves everything it replaces or moves in an Aerosine-backup folder next to the mods folder
#     (the last 3 installs are kept), so you can put anything back;
#   - larp zip: puts sdl3/SDL3.dll into larp's bin folder only where it's needed (the same rule as
#     install.bat: plain larp, or a pad connected that the layer can't read itself);
#   - keeps your settings, bookmarks and saved outfits (they aren't in the zip);
#   - darner: turns its mods folder on (DARNER_MODS=1 in darner-settings.txt), as install.bat does;
#   - remembers the folders it installed into in ~/.local/share/Aerosine (installs.txt, and the larp and
#     Vodka folders for next time), so update.sh finds every copy later, and writes the version into
#     the Aerosine folder (Aerosine/version.txt).
#  Rather do it by hand? INSTALL.txt has the steps (its Linux section). To update later, run update.sh
#  (in this zip, and in the Aerosine folder of every install).
#
#  Where Windows has %LOCALAPPDATA%, a Wine prefix has drive_c/users/<you>/AppData/Local. Prefixes are found
#  in ~/.wine, Steam's compatdata (every library, Flatpak and Snap Steam too), Lutris and Heroic (~/Games),
#  Bottles, umu, larp's own (~/.local/share/larp/pfx), WINEPREFIX, and a layer that is running now.
#
#  Run without options, it asks first: [1] find the game by itself (recommended), or [2] paste the
#  folder you start the game from.
#
#  Options (any of them skips that first question):
#    bash install.sh victory, darner or both     which layer (foxhound and Ocean Drive use VIctory's folder)
#    bash install.sh ~/Games/larp                which larp folder (larp zip): the one with bin/larp.exe
#    bash install.sh ~/Games/Nerr-Linux-x64      Nerr's folder works too: Aerosine goes into its runtime folder
#    bash install.sh ~/Games/vodka               Vodka's or vodka-rdna's folder (the one with vodka.exe; larp zip)
#    bash install.sh ~/src/bandaid               bandaid (a larp fork built from source; larp zip)
#    bash install.sh minixs                      MiniXS: %LOCALAPPDATA%\larp\mods in its Wine prefix
#    bash install.sh "<a Wine prefix>"           VIctory / darner zip: the layers' folders in that prefix
#    bash install.sh "<a mods folder>"           installs into that mods folder as it is
#    -y, --yes     don't ask; install into what it finds (stops if that isn't clear)
#    --nopause     accepted for update.sh (nothing waits for a key here anyway)
#  For update.sh (they change nothing and print one line per copy:
#  AEROSINE-INSTALL|<layer>|<zip: vd, larp or any>|<what to pass to install.sh>|<mods folder>|<version>):
#    --list             every copy of Aerosine on this computer: found the way [1] finds the layers, plus the
#                       folders in installs.txt; only mods folders with Aerosine.asi in them
#    --which "<folder>" the one copy a folder (or victory, darner, minixs) means; version - when Aerosine
#                       isn't there yet
#  Exit code: 0 done or nothing to do, 1 something failed (it says what).
#
#  Written for Aerosine 0.12.1 from install.bat, with the Wine/Proton detection of herabel's pull request
#  #42 (github.com/herabel). Plain ASCII and LF line endings on purpose: release.bat checks both.
# =================================================================================================

if [ -z "${BASH_VERSION:-}" ]; then
  echo "Run this with bash:  bash install.sh" >&2
  exit 1
fi
shopt -s nullglob nocaseglob extglob

VER="{VERSION}"
case "$VER" in "{"*) VER="dev" ;; esac

SRC="$(cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
KS_DATA="${XDG_DATA_HOME:-$HOME/.local/share}/Aerosine"

YES=""
WANT=""
LISTMODE=""
RC=0
NDONE=0
NMOVED=0
NOTE_SRC=""
FIRST_T=""
REC=""
STAMP=""
BK=""
BKROOT=""
SAID_FOR=""
MODE="auto"
OTHERPADS=""

# ---- Small helpers ------------------------------------------------------------------------------------------
say() { printf '%s\n' "$*"; }
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }
# The full path, also for a path that doesn't exist yet; symlinks resolved, no trailing slash.
full() { local p; p="$(readlink -m -- "$1" 2>/dev/null)" || p="$1"; [ -n "$p" ] || p="/"; printf '%s' "$p"; }
# Is there a file or folder matching PATTERN in DIR (case-insensitive, as Windows and Wine are)?
has() { local f; for f in "$1"/$2; do [ -e "$f" ] && return 0; done; return 1; }
first() { local f; for f in "$1"/$2; do [ -e "$f" ] && { printf '%s' "$f"; return 0; }; done; return 1; }
same_file() { cmp -s -- "$1" "$2" 2>/dev/null; }
# Does folder $2 already hold every file of folder $1, the same? (then copying $1 over it replaces nothing)
same_tree() {
  local f
  while IFS= read -r -d '' f; do
    same_file "$1/$f" "$2/$f" || return 1
  done < <(cd -- "$1" && find . -type f -print0 2>/dev/null)
  return 0
}
# A line typed by the user (stdin); empty on end of input.
ask_line() { local a=""; if IFS= read -r -p "$1" a; then REPLY="$a"; return 0; fi; REPLY="$a"; return 1; }
# One of the KEYS (case-insensitive), asked until one is typed; Q (or end of input) when the input ends.
ask_key() {
  local keys k
  keys="$(lower "$2")"
  while :; do
    k=""
    IFS= read -r -p "$1" k || { REPLY="q"; return 0; }
    k="$(lower "${k:0:1}")"
    if [ -n "$k" ] && [[ "$keys" == *"$k"* ]]; then REPLY="$k"; return 0; fi
  done
}
# A path pasted or dragged in: quotes, file:// and a terminal's backslash escapes taken off, ~ expanded,
# Z:\ (Wine's drive for /) read as the Linux path.
clean_path() {
  local p="$1"
  p="${p#"${p%%[![:space:]]*}"}"; p="${p%"${p##*[![:space:]]}"}"
  p="${p#\"}"; p="${p%\"}"; p="${p#\'}"; p="${p%\'}"
  case "$p" in file://*) p="${p#file://}"; p="$(printf '%b' "${p//%/\\x}")" ;; esac
  if [[ "$p" == [zZ]:\\* || "$p" == [zZ]:/* ]]; then p="${p:2}"; p="${p//\\//}"; fi
  [[ "$p" == *'\ '* ]] && p="${p//\\ / }"
  # shellcheck disable=SC2088  # a typed ~ is matched as text here, on purpose
  case "$p" in "~") p="$HOME" ;; "~/"*) p="$HOME/${p#\~/}" ;; esac
  printf '%s' "$p"
}

# ---- Wine prefixes ------------------------------------------------------------------------------------------
# PREFIXES: every Wine prefix found (a folder with drive_c). AEROSINE_PREFIX_SEARCH (the tests: folders separated
# by :) replaces where they're looked for, and running programs aren't read then.
PREFIXES=()
PREFIXES_DONE=""
add_prefix() {
  local p
  [ -n "$1" ] || return 0
  [ -d "$1/drive_c" ] || return 0
  p="$(full "$1")"
  local q
  for q in "${PREFIXES[@]}"; do [ "$q" = "$p" ] && return 0; done
  PREFIXES+=("$p")
}
steam_libraries() {
  local root lib
  for root in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.steam/root" \
              "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam" \
              "$HOME/.var/app/com.valvesoftware.Steam/data/Steam" "$HOME/snap/steam/common/.local/share/Steam"; do
    [ -d "$root/steamapps" ] || continue
    printf '%s\n' "$root"
    if [ -f "$root/steamapps/libraryfolders.vdf" ]; then
      while IFS= read -r lib; do
        lib="${lib//\\\\/\\}"
        [ -d "$lib/steamapps" ] && printf '%s\n' "$lib"
      done < <(sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$root/steamapps/libraryfolders.vdf")
    fi
  done
}
find_prefixes() {
  [ -n "$PREFIXES_DONE" ] && return 0
  PREFIXES_DONE=1
  local d lib pid ev
  if [ -n "${AEROSINE_PREFIX_SEARCH:-}" ]; then
    local IFS=':'
    for d in $AEROSINE_PREFIX_SEARCH; do
      add_prefix "$d"
      local e
      while IFS= read -r e; do add_prefix "${e%/drive_c}"; done < <(find "$d" -maxdepth 4 -type d -name drive_c 2>/dev/null)
    done
    return 0
  fi
  add_prefix "${WINEPREFIX:-}"
  add_prefix "$HOME/.wine"
  while IFS= read -r lib; do
    for d in "$lib"/steamapps/compatdata/*/pfx; do add_prefix "$d"; done
  done < <(steam_libraries | awk '!seen[$0]++')
  for d in "$HOME"/.local/share/*/pfx "$HOME"/.local/share/*/prefix "$HOME"/.local/share/*/*/pfx \
           "$HOME"/Games/* "$HOME"/Games/*/* "$HOME"/Games/*/pfx "$HOME"/Games/umu/* \
           "$HOME"/Games/Heroic/Prefixes/* "$HOME"/Games/Heroic/Prefixes/*/* \
           "$HOME"/.local/share/bottles/bottles/* "$HOME"/.var/app/com.usebottles.bottles/data/bottles/bottles/* \
           "$HOME"/.var/app/com.heroicgameslauncher.hgl/config/heroic/Prefixes/* \
           "$HOME"/.local/share/lutris/runners/wine/prefixes/* "$HOME"/.local/share/wineprefixes/*; do
    add_prefix "$d"
  done
  # The prefixes programs run in now (a layer running: the one it uses).
  for ev in /proc/[0-9]*/environ; do
    pid="${ev#/proc/}"; pid="${pid%/environ}"
    d="$(tr '\0' '\n' < "$ev" 2>/dev/null | sed -n 's/^WINEPREFIX=//p' | head -n 1)"
    [ -n "$d" ] && add_prefix "$d"
    d="$(tr '\0' '\n' < "$ev" 2>/dev/null | sed -n 's/^STEAM_COMPAT_DATA_PATH=//p' | head -n 1)"
    [ -n "$d" ] && add_prefix "$d/pfx"
  done
  return 0
}
# A prefix's AppData\Local folders, one per Wine user (Proton's steamuser, or your name).
prefix_locals() {
  local u
  for u in "$1"/drive_c/users/*; do
    [ -d "$u" ] || continue
    case "$(lower "${u##*/}")" in public|default|"all users") continue ;; esac
    [ -d "$u/AppData/Local" ] && printf '%s\n' "$u/AppData/Local"
  done
}
# The prefix a path is inside (the folder above its drive_c), or nothing.
prefix_of() {
  local p
  p="$(full "$1")"
  case "$p" in */drive_c/*|*/drive_c) printf '%s' "${p%%/drive_c*}" ;; *) return 1 ;; esac
}
# A Windows path (C:\..., Z:\...) as seen in a prefix, on Linux: through the prefix's dosdevices.
win_to_unix() {
  local pfx="$1" w="$2" drv rest base
  [[ "$w" == [a-zA-Z]:* ]] || { printf '%s' "$w"; return 0; }
  drv="$(lower "${w:0:1}")"; rest="${w:2}"; rest="${rest//\\//}"
  base=""
  [ -n "$pfx" ] && [ -e "$pfx/dosdevices/$drv:" ] && base="$(full "$pfx/dosdevices/$drv:")"
  if [ -z "$base" ]; then
    case "$drv" in z) base="" ;; c) [ -n "$pfx" ] && base="$pfx/drive_c" || return 1 ;; *) return 1 ;; esac
  fi
  printf '%s' "$base$rest"
}

# ---- Programs running now: their .exe paths (Linux paths), from /proc ---------------------------------------
# One line per program: the path of the .exe it runs (Wine's C:\ and Z:\ paths read through its prefix).
running_exes() {
  [ -n "${AEROSINE_LARP_SEARCH:-}${AEROSINE_PREFIX_SEARCH:-}" ] && return 0
  local c pid arg pfx p
  for c in /proc/[0-9]*/cmdline; do
    pid="${c#/proc/}"; pid="${pid%/cmdline}"
    [ "$pid" = "$$" ] && continue
    pfx=""
    while IFS= read -r -d '' arg; do
      case "$(lower "$arg")" in *.exe) ;; *) continue ;; esac
      if [[ "$arg" == [a-zA-Z]:* ]]; then
        [ -z "$pfx" ] && pfx="$(tr '\0' '\n' < "/proc/$pid/environ" 2>/dev/null | sed -n 's/^WINEPREFIX=//p' | head -n 1)"
        p="$(win_to_unix "$pfx" "$arg")" || continue
      else
        p="$arg"
      fi
      [ -f "$p" ] && printf '%s|%s\n' "$p" "$pfx"
      break
    done < "$c" 2>/dev/null
  done
}
# Is one of these programs (larp.exe ...) running? Sets RUNNING to its name.
is_running() {
  RUNNING=""
  [ -n "${AEROSINE_TEST_RUNNING:-}" ] && { local n; for n in "$@"; do [[ " $(lower "$AEROSINE_TEST_RUNNING") " == *" $(lower "$n") "* ]] && { RUNNING="$n"; return 0; }; done; return 1; }
  [ -n "${AEROSINE_LARP_SEARCH:-}${AEROSINE_PREFIX_SEARCH:-}" ] && return 1
  local line exe n
  while IFS= read -r line; do
    exe="$(lower "${line%%|*}")"; exe="${exe##*/}"
    for n in "$@"; do [ "$exe" = "$(lower "$n")" ] && { RUNNING="$n"; return 0; }; done
  done < <(running_exes)
  return 1
}
wait_closed() {
  while is_running "$@"; do
    say ""
    say " $RUNNING is running. Close the game first: its files can't be replaced while it runs."
    if [ -n "$YES" ]; then RC=1; return 1; fi
    ask_line " Close it, then press Enter here to go on (or Ctrl+C to stop). " || { RC=1; return 1; }
  done
  return 0
}

# ---- Backups ------------------------------------------------------------------------------------------------
make_backup() {
  [ -d "$BK" ] && return 0
  mkdir -p -- "$BK" 2>/dev/null
  [ -d "$BK" ] && return 0
  say "   Couldn't make the backup folder \"$BK\", so nothing here was changed."
  RC=1; return 1
}
# Move a file or folder into this install's backup folder. $2: what it is.
to_backup() {
  make_backup || return 1
  local name dest
  name="${1##*/}"
  dest="$BK/$name"
  if [ -e "$dest" ]; then
    case "$name" in ?*.*) dest="$BK/${name%.*}-$RANDOM.${name##*.}" ;; *) dest="$BK/$name-$RANDOM" ;; esac
  fi
  if mv -f -- "$1" "$dest" 2>/dev/null; then
    say "   Moved $2 out: \"$name\""
    NMOVED=$((NMOVED + 1)); return 0
  fi
  say "   Couldn't move \"$1\". Close the game and run install.sh again."
  RC=1; return 1
}
# Save a copy of a file about to be replaced (unless it's the same file).
save_file() {
  [ -e "$1" ] || return 0
  same_file "$1" "$2" && return 0
  make_backup || return 1
  cp -f -- "$1" "$BK/${1##*/}" 2>/dev/null && return 0
  say "   Couldn't save a copy of \"$1\", so it wasn't replaced."
  RC=1; return 1
}
save_dir() {
  make_backup || return 1
  cp -R -- "$1" "$BK/${1##*/}" 2>/dev/null && return 0
  say "   Couldn't save a copy of \"$1\", so it wasn't replaced."
  RC=1; return 1
}
# Keep the newest 3 backups (only folders this installer named).
prune() {
  [ -d "$BKROOT" ] || return 0
  local d n=0
  while IFS= read -r d; do
    n=$((n + 1))
    [ "$n" -gt 3 ] && rm -rf -- "${BKROOT:?}/${d:?}"
  done < <(cd -- "$BKROOT" && ls -1d 20??-??-??_* 2>/dev/null | sort -r)
  return 0
}

# ---- Second copies --------------------------------------------------------------------------------------------
# A second copy of Aerosine? (an .asi other than Aerosine.asi with Aerosine's code in it). Linux names are
# case-sensitive, so only "Aerosine.asi" itself is the one; ViceHook loads every .asi, aerosine.asi too.
check_asi() {
  [ "${1##*/}" = "Aerosine.asi" ] && return 0
  LC_ALL=C grep -a -q -F "Despawn Previous" -- "$1" 2>/dev/null || return 0
  LC_ALL=C grep -a -q -F -e "[Aerosine] " -e "[Kerosene] " -e "[ViceVI]" -- "$1" 2>/dev/null || return 0
  to_backup "$1" "a second copy of Aerosine"
}
check_dll() {
  [ "${1##*/}" = "ViceHook.dll" ] && return 0
  LC_ALL=C grep -a -q -F "no .asi plugins in the ViceHook folder" -- "$1" 2>/dev/null || return 0
  to_backup "$1" "a second copy of ViceHook"
}
stray_zip() {
  [ -f "$1/mods/Aerosine.asi" ] || return 0
  if [ "$(full "$1")" = "$SRC" ]; then NOTE_SRC=1; return 0; fi
  say "   Note: \"${1##*/}\" here is an extracted Aerosine zip. Nothing loads from it: you can delete it."
}

# ---- Remember a folder installed into: installs.txt (REC: layer|zip|what to pass to install.sh; $1 the mods
#      folder), one line per mods folder, for update.sh ------------------------------------------------------
remember() {
  local f="$KS_DATA/installs.txt" new="$REC|$1" m tmp
  mkdir -p -- "$KS_DATA" 2>/dev/null || return 0
  m="$1"
  tmp="$f.tmp.$$"
  { [ -f "$f" ] && awk -F'|' -v m="$m" 'NF == 4 && $4 != m && $0 ~ /[^[:space:]]/' "$f"; printf '%s\n' "$new"; } > "$tmp" 2>/dev/null \
    && mv -f -- "$tmp" "$f" 2>/dev/null
  rm -f -- "$tmp" 2>/dev/null
  return 0
}
remember_folder() { mkdir -p -- "$KS_DATA" 2>/dev/null && printf '%s\n' "$2" > "$KS_DATA/$1" 2>/dev/null; return 0; }

# ---- Install into one mods folder ------------------------------------------------------------------------------
# $1 the mods folder   $2 what it's for   $3 the folder Aerosine-backup goes in   $4 the menu key, or ""
install_mods() {
  local T same="" f d
  T="$(full "$1")"
  BKROOT="$(full "$3")/Aerosine-backup"
  BK="$BKROOT/$STAMP"
  say ""
  say " $2:"
  say "   \"$T\""
  [ "$T" = "$SRC/mods" ] && same=1
  [ -d "$T" ] || mkdir -p -- "$T" 2>/dev/null
  if [ ! -d "$T" ] || [ ! -w "$T" ]; then
    say "   Couldn't make or write to this folder. Is the path right, and can you write there?"
    RC=1; return 1
  fi
  # Second copies of Aerosine: any other .asi with Aerosine's code in it. ViceHook loads every .asi in this
  # folder, so each one would run Aerosine again.
  for f in "$T"/*.asi; do [ -f "$f" ] && { check_asi "$f" || return 1; }; done
  # Second copies of ViceHook: the layer loads every .dll here, and each ViceHook loads the plugins again.
  for f in "$T"/*.dll; do [ -f "$f" ] && { check_dll "$f" || return 1; }; done
  # The zip's mods folder copied into the mods folder (mods/mods): nothing in it loads, but it's a second copy.
  if [ -f "$T/mods/Aerosine.asi" ] && [ "$(full "$T/mods")" != "$SRC/mods" ]; then
    to_backup "$T/mods" "a second copy in mods/mods" || return 1
  fi
  for d in "$T"/Aerosine-*/; do stray_zip "${d%/}"; done
  # An Aerosine folder spelt otherwise (aerosine): Wine finds either, so it becomes the one the zip has.
  # shellcheck disable=SC2043  # a glob: case-insensitive, so it finds "aerosine" (or "Aerosine" itself)
  for d in "$T"/aerosine/; do
    d="${d%/}"
    if [ "${d##*/}" != "Aerosine" ] && [ ! -e "$T/Aerosine" ]; then mv -- "$d" "$T/Aerosine" 2>/dev/null; fi
  done
  if [ -z "$same" ]; then
    # Save what gets replaced, then copy (over the Aerosine folder: your own files in it stay).
    save_file "$T/Aerosine.asi" "$SRC/mods/Aerosine.asi" || return 1
    save_file "$T/ViceHook.dll" "$SRC/mods/ViceHook.dll" || return 1
    if [ -d "$T/Aerosine" ] && ! same_tree "$SRC/mods/Aerosine" "$T/Aerosine"; then save_dir "$T/Aerosine" || return 1; fi
    if ! cp -f -- "$SRC/mods/Aerosine.asi" "$T/Aerosine.asi" 2>/dev/null \
      || ! cp -f -- "$SRC/mods/ViceHook.dll" "$T/ViceHook.dll" 2>/dev/null \
      || ! { mkdir -p -- "$T/Aerosine" && cp -R -f -- "$SRC/mods/Aerosine/." "$T/Aerosine/"; } 2>/dev/null; then
      say "   Copying failed: is the disk full, or the game still running? Close the game and run install.sh again."
      RC=1; return 1
    fi
  fi
  if ! same_file "$SRC/mods/Aerosine.asi" "$T/Aerosine.asi" || ! same_file "$SRC/mods/ViceHook.dll" "$T/ViceHook.dll" \
     || [ ! -f "$T/Aerosine/banner.png" ]; then
    say "   Copying failed: is the disk full, or the game still running? Close the game and run install.sh again."
    RC=1; return 1
  fi
  say "   Installed: Aerosine.asi, ViceHook.dll and the Aerosine folder."
  [ -d "$BK" ] && say "   Old files saved in \"$BK\""
  [ -n "$4" ] && say "   In game, open the menu with $4."
  # The version, for update.sh and for you; and this folder in installs.txt, so update.sh finds it again.
  printf '%s\n' "$VER" > "$T/Aerosine/version.txt" 2>/dev/null
  [ -n "$REC" ] && remember "$T"
  [ -z "$FIRST_T" ] && FIRST_T="$T"
  NDONE=$((NDONE + 1))
  prune
  return 0
}

# ---- The loader (xinput1_4.dll) into folder $1 (LD: its path) ----------------------------------------------------
# Returns 2 when the user said no to replacing another mod's file of that name.
loader_check() {
  LD_SAME=""
  [ -e "$LD" ] || return 0
  same_file "$SRC/bin/xinput1_4.dll" "$LD" && { LD_SAME=1; return 0; }
  [ -e "$1/mods/ViceHookLoader.log" ] && return 0
  [ -e "$1/mods/ViceHook.dll" ] && return 0
  say ""
  say " \"$1\""
  say "   ${LD##*/} is already there and it isn't ViceHook's loader (another mod's?)."
  say "   Aerosine needs that file. If you go on, the old one is saved in the Aerosine-backup folder."
  [ -n "$YES" ] && return 0
  ask_key "   Replace it? (Y/N) " yn
  [ "$REPLY" = "y" ] && return 0
  say "   Skipped this folder; nothing was changed in it."
  return 2
}
loader_copy() {
  if [ -z "$LD_SAME" ] && [ "$(full "$(dirname -- "$LD")")" != "$SRC/bin" ]; then
    save_file "$LD" "$SRC/bin/xinput1_4.dll" || return 1
    cp -f -- "$SRC/bin/xinput1_4.dll" "$LD" 2>/dev/null
  fi
  same_file "$SRC/bin/xinput1_4.dll" "$LD" && return 0
  say "   Copying failed: is the disk full, or the game still running? Close the game and run install.sh again."
  RC=1; return 1
}
proton_note() {
  say "   Under Proton the loader must be the one in bin (native). If Aerosine doesn't start, add"
  say "   WINEDLLOVERRIDES=\"xinput1_4=n,b\" to the game's launch (Steam: Properties, Launch Options:"
  say "   WINEDLLOVERRIDES=\"xinput1_4=n,b\" %command%). bin/../mods/ViceHookLoader.log shows whether it ran."
}

# ---- Install into one larp folder ($1: the one with bin/larp.exe) ---------------------------------------------
install_larp() {
  local R NERR="" NROOT f rc
  R="$(full "$1")"
  LD="$R/bin/xinput1_4.dll"
  NROOT="$(full "$R/..")"
  [ -e "$NROOT/Nerr Launcher.exe" ] || has "$NROOT" "Nerr?Launcher*" && NERR=1
  REC="larp|larp|$R"
  [ -n "$NERR" ] && REC="Nerr|larp|$R"
  wait_closed larp.exe || return 1
  loader_check "$R"; rc=$?
  [ "$rc" -eq 2 ] && return 0
  install_mods "$R/mods" "larp" "$R" "" || return 1
  loader_copy || return 1
  say "   Installed: bin/xinput1_4.dll (the loader that starts ViceHook when larp starts)."
  sdl3_into "$R/bin" "bin/"
  # Aerosine or ViceHook put where nothing loads them (bin/, or larp's folder itself).
  for f in "$R/bin/Aerosine.asi" "$R/Aerosine.asi"; do [ -f "$f" ] && { to_backup "$f" "an Aerosine.asi in the wrong folder" || return 1; }; done
  for f in "$R/bin/ViceHook.dll" "$R/ViceHook.dll"; do [ -f "$f" ] && { to_backup "$f" "a ViceHook.dll in the wrong folder" || return 1; }; done
  if [ -n "$NERR" ]; then nerr_extras "$R" "$NROOT" || return 1; fi
  [ -z "$NERR" ] && say "   In game, open the menu with F4 (larp keeps F5 to F10: F5 is its force on-foot toggle)."
  proton_note
  remember_folder installer-larp-folder.txt "$R"
  return 0
}

# ---- Nerr only: notes, and Aerosine copied by hand into Nerr's own folder (nothing loads it there) ------------
nerr_extras() {
  local R="$1" NROOT="$2" f t
  if [ "$SRC" != "$NROOT" ]; then
    for f in "$NROOT/mods/Aerosine.asi" "$NROOT/mods/ViceHook.dll" "$NROOT/mods/Aerosine"; do
      [ -e "$f" ] && { to_backup "$f" "a copy in Nerr's own folder, where nothing loads it," || return 1; }
    done
    if [ -f "$NROOT/bin/xinput1_4.dll" ] && same_file "$SRC/bin/xinput1_4.dll" "$NROOT/bin/xinput1_4.dll"; then
      to_backup "$NROOT/bin/xinput1_4.dll" "a loader in Nerr's own folder, where nothing loads it," || return 1
    fi
  fi
  say "   Nerr: Aerosine is in its runtime folder. Start the game from Nerr Launcher as usual."
  say "   In game, open the menu with F5 (Nerr keeps F1 to F4 for its panels, F7 for Menyoo, F9 for the mouse)."
  say "   Ghost Observer is on Home there; change keys in Aerosine's Settings, Hotkeys."
  [ "$SRC" = "$NROOT" ] && say "   You extracted the zip into Nerr's own folder: the bin and mods folders it made there aren't used."
  local NM=""
  for t in "$R/options.ini" "$R"/data/*/settings.ini; do
    [ -f "$t" ] && grep -q -i -E '^[[:space:]]*load_mods[[:space:]]*=[[:space:]]*(on|1|true)' -- "$t" && NM=1
  done
  [ -n "$NM" ] && say "   Note: Nerr's own \"Load local DLL and ASI mods\" is on. Aerosine doesn't need it: turn it off in Nerr Launcher or F1, or Aerosine may load twice."
  return 0
}

# ---- Install into bandaid (or larp built from source): $1 the folder with the program (target/release) --------
install_bandaid() {
  local R UP rc
  R="$(full "$1")"
  LD="$R/xinput1_4.dll"
  kind "$R"
  local K="$KIND"
  REC="$K|larp|$R"
  wait_closed bandaid.exe bandaid-launcher.exe || return 1
  if [ "$K" = "larp (built from source)" ]; then wait_closed larp.exe || return 1; fi
  loader_check "$R"; rc=$?
  [ "$rc" -eq 2 ] && return 0
  install_mods "$R/mods" "$K" "$R" "" || return 1
  loader_copy || return 1
  say "   Installed: xinput1_4.dll beside the program (the zip's bin/xinput1_4.dll: it has no bin folder, it"
  say "   loads the copy beside it)."
  sdl3_into "$R" ""
  UP="$(full "$R/..")"
  [ "$UP" != "$R" ] && [ -e "$UP/mods/ViceHook.dll" ] && say "   Note: there's another ViceHook.dll in \"$UP/mods\". The loader starts that one first: take it out."
  say "   In game, open the menu with F4 ($K keeps F5 to F10 as larp does)."
  say "   Note: \"cargo clean\" deletes target/ and Aerosine with it; run install.sh again after one."
  proton_note
  remember_folder installer-larp-folder.txt "$R"
  return 0
}

# ---- Install into one larp-more-better folder ($1: the one with larp-launcher.exe) ------------------------------
# It loads mods itself, so Aerosine goes in mods with no loader, and one from an earlier install goes: 0.9 can stop at
# startup with it (issue #594). As :install_lmb in install.bat, which says why.
our_loader() {
  [ -f "$1" ] || return 1
  same_file "$SRC/bin/xinput1_4.dll" "$1" || LC_ALL=C tr -d '\000' < "$1" 2>/dev/null | LC_ALL=C grep -a -q -F "ViceHook"
}
install_lmb() {
  local R f up
  R="$(full "$1")"
  REC="larp-more-better|larp|$R"
  wait_closed larp.exe larp-znver5.exe || return 1
  install_mods "$R/mods" "larp-more-better" "$R" "F4 (larp-more-better keeps F5 to F10 and Ctrl+F12 for its own keys)" || return 1
  if our_loader "$R/bin/xinput1_4.dll" || { [ -f "$R/bin/xinput1_4.dll" ] && [ -e "$R/mods/ViceHookLoader.log" ]; }; then
    to_backup "$R/bin/xinput1_4.dll" "the larp loader in bin (larp-more-better loads mods itself)" || return 1
  fi
  if is_lmb9 "$R" && our_loader "$R/xinput1_4.dll"; then
    to_backup "$R/xinput1_4.dll" "the larp loader beside larp.exe (larp-more-better 0.9 can stop at startup with it)" || return 1
  fi
  # Only the first ViceHook that starts is used, and an older one here can start before the one in mods.
  for f in "$R/bin/Aerosine.asi" "$R/Aerosine.asi"; do [ -f "$f" ] && { to_backup "$f" "an Aerosine.asi in the wrong folder" || return 1; }; done
  for f in "$R/bin/ViceHook.dll" "$R/ViceHook.dll"; do [ -f "$f" ] && { to_backup "$f" "a ViceHook.dll in the wrong folder" || return 1; }; done
  if is_lmb9 "$R"; then
    [ -e "$R/xinput1_4.dll" ] && say "   Note: another mod's xinput1_4.dll is beside larp.exe. If the game doesn't start, move that file away first."
    up="$(full "$R/..")"
    if [ -e "$up/mods/ViceHook.dll" ]; then
      say "   Note: there is another ViceHook one folder up, and it starts instead of this one. Move that folder away:"
      say "     \"$up/mods\""
    fi
  fi
  remember_folder installer-larp-folder.txt "$R"
  return 0
}

# ---- Install into one Vodka folder: $1 the one with vodka.exe -----------------------------------------------
install_vodka() {
  local R UP f rc VNAME VEXE VMEMO tqn
  R="$(full "$1")"
  LD="$R/xinput1_4.dll"
  kind "$R"; VNAME="$KIND"; VEXE="vodka.exe"; VMEMO="installer-vodka-folder.txt"
  case "$VNAME" in
    vodka-rdna) VMEMO="installer-vodka-rdna-folder.txt" ;;
    "Vodka Continued") VEXE="vodka-continued.exe"; VMEMO="installer-vodka-continued-folder.txt" ;;
    Tequila) VEXE="tequila.exe"; VMEMO="installer-tequila-folder.txt" ;;
    *) VNAME="Vodka" ;;
  esac
  REC="$VNAME|larp|$R"
  wait_closed "$VEXE" || return 1
  # Vodka releases before the rename ran as larp.exe (beside vodka-launcher.exe).
  if ! has "$R" "$VEXE"; then wait_closed larp.exe || return 1; fi
  loader_check "$R"; rc=$?
  [ "$rc" -eq 2 ] && return 0
  # Aerosine put into Tequila's native folder (0.15.5): its settings come along, unless there are some already, and
  # its files go to the backup.
  tqn=""; [ "$VNAME" = "Tequila" ] && [ -f "$R/native/mods/Aerosine.asi" ] && tqn=1
  if [ -n "$tqn" ] && [ -d "$R/native/mods/Aerosine" ] && [ ! -e "$R/mods/Aerosine/settings.ini" ]; then
    { mkdir -p -- "$R/mods/Aerosine" && cp -r -- "$R/native/mods/Aerosine/." "$R/mods/Aerosine/"; } || { say "   Couldn't copy the settings from \"$R/native/mods\"."; RC=1; return 1; }
  fi
  install_mods "$R/mods" "$VNAME" "$R" "" || return 1
  if [ -n "$tqn" ]; then
    for f in "$R/native/mods/Aerosine.asi" "$R/native/mods/ViceHook.dll"; do [ -f "$f" ] && { to_backup "$f" "a copy in Tequila's native folder" || return 1; }; done
    if [ -f "$R/native/xinput1_4.dll" ] && [ -f "$R/native/mods/ViceHookLoader.log" ]; then to_backup "$R/native/xinput1_4.dll" "a loader in Tequila's native folder" || return 1; fi
  fi
  loader_copy || return 1
  say "   Installed: xinput1_4.dll beside $VEXE (the zip's bin/xinput1_4.dll: $VNAME has no bin folder,"
  say "   it loads the copy beside $VEXE)."
  sdl3_into "$R" ""
  [ "$SRC" = "$R" ] && say "   You extracted the zip into Vodka's folder: the bin folder it made there isn't used."
  for f in "$R/Aerosine.asi" "$R/bin/Aerosine.asi"; do [ -f "$f" ] && { to_backup "$f" "an Aerosine.asi in the wrong folder" || return 1; }; done
  for f in "$R/ViceHook.dll" "$R/bin/ViceHook.dll"; do [ -f "$f" ] && { to_backup "$f" "a ViceHook.dll in the wrong folder" || return 1; }; done
  # The loader looks in the folder above for mods/ViceHook.dll first (that's larp's layout): one there would
  # start instead of this one.
  UP="$(full "$R/..")"
  if [ "$UP" != "$R" ] && [ -e "$UP/mods/ViceHook.dll" ]; then
    say ""
    say "   Note: there's another ViceHook.dll in \"$UP/mods\" (the folder above Vodka's)."
    say "   The loader starts that one, not this install, so Aerosine may be an older copy or not start."
    say "   Move Vodka's folder out of \"$UP\", or take that mods folder out of it. Nothing was changed there."
  fi
  say "   In game, open the menu with F4 ($VNAME keeps $([ "$VNAME" = "Tequila" ] && printf "F1, F3 and F5 to F12" || printf "F5 to F10") for its own keys)."
  proton_note
  remember_folder "$VMEMO" "$R"
  return 0
}

# ---- MiniXS: %LOCALAPPDATA%\larp\mods in its prefix ($1). No loader: MiniXS loads that folder itself. --------
install_minixs() {
  local M="$1"
  REC="MiniXS|any|$(full "$M")"
  wait_closed MiniXS.exe || return 1
  install_mods "$M" "MiniXS" "$(full "$M/..")" "F4 (MiniXS keeps F1, F3, F5 to F8, F10 and F12 for its own keys)" || return 1
  # A loader left beside MiniXS.exe (copied there from the larp zip) would load ViceHook a second time if the
  # folder above it had mods/ViceHook.dll; MiniXS doesn't need it.
  if [ -n "${MINIXS_EXE_DIR:-}" ] && [ -f "$MINIXS_EXE_DIR/xinput1_4.dll" ] && [ -f "$SRC/bin/xinput1_4.dll" ] \
     && same_file "$SRC/bin/xinput1_4.dll" "$MINIXS_EXE_DIR/xinput1_4.dll"; then
    say "   Note: there's a copy of the larp loader (xinput1_4.dll) beside MiniXS.exe. MiniXS doesn't need it: you can delete it."
  fi
  return 0
}

# ---- SDL 3 for the layer, only where it's needed (install.bat's :sdl3_into, 0.11.1, #108) ---------------------
# $1 the folder the layer loads SDL3.dll from (larp's bin, the folder with vodka.exe)   $2 how to name it ("bin/")
sdl3_into() {
  local D="$1" N="$2" OWNPS="" f dest
  [ -f "$SRC/sdl3/SDL3.dll" ] || return 0
  [ "$(full "$D")" = "$SRC/sdl3" ] && return 0
  has "$D" "SDL3.keep" && return 0
  for f in "$D"/*.exe; do LC_ALL=C grep -a -q -F "PlayStation pad connected" -- "$f" 2>/dev/null && OWNPS=1; done
  local SD
  SD="$(first "$D" "SDL3.dll")" || SD=""
  if [ -z "$OWNPS" ]; then
    if [ -n "$SD" ]; then
      same_file "$SRC/sdl3/SDL3.dll" "$SD" || say "   Kept the layer's own ${N}SDL3.dll."
      return 0
    fi
    if cp -f -- "$SRC/sdl3/SDL3.dll" "$D/SDL3.dll" 2>/dev/null && same_file "$SRC/sdl3/SDL3.dll" "$D/SDL3.dll"; then
      say "   Installed: ${N}SDL3.dll (SDL 3; there was none), so the layer reads PlayStation, Switch and other pads."
    else
      say "   Couldn't copy SDL3.dll to \"$D\" (only pads the layer can't read itself need it; Aerosine's menu reads"
      say "   PlayStation and Switch Pro pads anyway). The rest is installed."
    fi
    return 0
  fi
  other_pads
  if [ -n "$SD" ]; then
    if ! same_file "$SRC/sdl3/SDL3.dll" "$SD"; then say "   Kept the layer's own ${N}SDL3.dll (with it the layer reads its pads through SDL)."; return 0; fi
    if [ "$OTHERPADS" != "0" ] && [ "$OTHERPADS" != "?" ]; then
      say "   Kept: ${N}SDL3.dll, for the pad connected that the layer can't read itself (a DualSense's adaptive triggers stay off with it)."
      return 0
    fi
    if make_backup; then
      dest="$BK/SDL3.dll"; [ -e "$dest" ] && dest="$BK/SDL3-$RANDOM.dll"
      if mv -f -- "$SD" "$dest" 2>/dev/null; then
        say "   Took out ${N}SDL3.dll (Aerosine's copy from an earlier install; it's in the Aerosine-backup folder): the layer"
        say "   reads PlayStation pads itself again, with their adaptive triggers and light bar."
        return 0
      fi
    fi
    RC=0
    say "   Couldn't take out ${N}SDL3.dll. It turns a DualSense's adaptive triggers off: close the game and"
    say "   run install.sh again, or delete it yourself. The rest is installed."
    return 0
  fi
  if [ "$OTHERPADS" = "0" ] || [ "$OTHERPADS" = "?" ]; then
    say "   Not installed: ${N}SDL3.dll. The layer reads PlayStation pads itself (adaptive triggers, light bar), and"
    say "   Aerosine shows a Switch Pro pad to it as an Xbox pad. Another kind of pad (8BitDo, generic)? Copy"
    say "   sdl3/SDL3.dll yourself into \"$D\", with an empty SDL3.keep file beside it."
    return 0
  fi
  if cp -f -- "$SRC/sdl3/SDL3.dll" "$D/SDL3.dll" 2>/dev/null && same_file "$SRC/sdl3/SDL3.dll" "$D/SDL3.dll"; then
    say "   Installed: ${N}SDL3.dll (SDL 3), for the pad connected that the layer can't read itself. With it the"
    say "   layer reads every pad through SDL: a DualSense's adaptive triggers and light bar stay off."
  else
    say "   Couldn't copy SDL3.dll to \"$D\" (only pads the layer can't read itself need it; Aerosine's menu reads"
    say "   PlayStation and Switch Pro pads anyway). The rest is installed."
  fi
  return 0
}
# OTHERPADS: game controllers connected now that aren't Xbox (045e), Sony (054c), a Switch Pro pad (057e:2009) or
# Steam's own (28de: Steam Input shows pads to games as Xbox pads); "?" if it couldn't tell. Read from the kernel's
# input devices (a joystick handler, js*), once per run.
other_pads() {
  [ -n "$OTHERPADS" ] && return 0
  if [ -n "${AEROSINE_TEST_OTHER_PADS:-}" ]; then OTHERPADS="$AEROSINE_TEST_OTHER_PADS"; return 0; fi
  if [ ! -r /proc/bus/input/devices ]; then OTHERPADS="?"; return 0; fi
  OTHERPADS="$(awk '
    /^I:/ { v=""; p=""; for (i=1;i<=NF;i++) { if ($i ~ /^Vendor=/) v=tolower(substr($i,8)); if ($i ~ /^Product=/) p=tolower(substr($i,9)) } }
    /^H:/ { if ($0 ~ /js[0-9]/ && v != "") { if (!(v=="045e" || v=="054c" || v=="28de" || (v=="057e" && p=="2009"))) n++ } }
    END { print n+0 }' /proc/bus/input/devices 2>/dev/null)"
  [ -n "$OTHERPADS" ] || OTHERPADS="?"
  return 0
}

# ---- darner: turn its mods folder on (DARNER_MODS=1 in darner-settings.txt; install.bat's :darner_mods) ---------
# $1 darner's home   $2 the backup folder for the old file. Every other line is kept as it was (and its line ends).
darner_mods() {
  local DSET="$1/darner-settings.txt" DBK="$2" DM="" nl=$'\n' crlf=$'\r\n' t=""
  if [ -f "$DSET" ]; then
    t="$(cat -- "$DSET"; printf x)"; t="${t%x}"
    [[ "$t" == *"$crlf"* || -z "$t" ]] && nl="$crlf"
    DM="$(printf '%s' "$t" | awk '
      { sub(/\r$/, ""); k=$0; gsub(/^[ \t]+|[ \t]+$/, "", k); e=index(k, "="); key=""; if (e > 1) { key=k; key=substr(k,1,e-1); gsub(/[ \t]+$/, "", key) }
        u=toupper(key)
        if (u == "DARNER_MODS") { n++; v=substr(k,e+1); gsub(/^[ \t]+|[ \t]+$/, "", v); if (v == "1") on++ } else if (u == "DARNER_NO_MODS") nm++ }
      END { if (n == 1 && on == 1 && nm == 0) print "on"; else if (n > 0 || nm > 0) print "set"; else print "added" }')"
  else
    DM="made"
    nl="$crlf"
  fi
  if [ "$DM" = "on" ]; then say "   darner's mods folder is on: DARNER_MODS=1 is in \"$DSET\""; return 0; fi
  local out
  if [ "$DM" = "made" ]; then
    out="DARNER_MENU_SETTINGS_VERSION=3${nl}DARNER_MODS=1${nl}"
  else
    out="$(printf '%s' "$t" | awk -v RS='\n' '
      { line=$0; sub(/\r$/, "", line); k=line; gsub(/^[ \t]+|[ \t]+$/, "", k); e=index(k, "="); key=""
        if (e > 1) { key=substr(k,1,e-1); gsub(/[ \t]+$/, "", key) }
        u=toupper(key); if (u == "DARNER_MODS" || u == "DARNER_NO_MODS") next
        keep[++n]=line }
      END { while (n > 0 && keep[n] ~ /^[ \t]*$/) n--; for (i=1;i<=n;i++) print keep[i] }')"
    out="${out//$'\n'/$nl}"
    [ -n "$out" ] && out="$out$nl"
    out="${out}DARNER_MODS=1${nl}"
  fi
  if [ "$DM" != "made" ]; then
    mkdir -p -- "$DBK" 2>/dev/null && cp -f -- "$DSET" "$DBK/darner-settings.txt" 2>/dev/null || DM="fail"
  else
    mkdir -p -- "$1" 2>/dev/null || DM="fail"
  fi
  if [ "$DM" != "fail" ] && printf '%s' "$out" > "$DSET.tmp.$$" 2>/dev/null && mv -f -- "$DSET.tmp.$$" "$DSET" 2>/dev/null; then
    case "$DM" in
      added) say "   Turned darner's mods folder on: added DARNER_MODS=1 to \"$DSET\"" ;;
      set) say "   Turned darner's mods folder on: DARNER_MODS=1 in \"$DSET\" (a DARNER_MODS or DARNER_NO_MODS line that kept it off is gone)" ;;
      made) say "   Turned darner's mods folder on: made \"$DSET\" with DARNER_MODS=1" ;;
    esac
    say "   (darner v2026.12.08.01 and newer load mods only with it; older versions ignore it.)"
    [ "$DM" != "made" ] && say "   The old file is saved in \"$DBK\""
    say "   If a darner update resets its settings and Aerosine stops loading, run install.sh again."
    return 0
  fi
  rm -f -- "$DSET.tmp.$$" 2>/dev/null
  say "   Couldn't turn darner's mods folder on by itself. darner v2026.12.08.01 and newer load mods only"
  say "   with it: with darner closed, add this line to \"$DSET\""
  say "     DARNER_MODS=1"
  say "   or start darner with:  darner.exe --set DARNER_MODS=1"
  return 0
}

# =================================================================================================================
#  Which layer is a folder?
# =================================================================================================================
# Is $1 larp's folder (or its bin folder, or Nerr's folder)? Sets LARP to larp's folder.
is_larp() {
  [ -n "$1" ] && [ -d "$1" ] || return 1
  local P
  P="$(full "$1")"
  if has "$P/bin" "larp*.exe" || is_lmb9 "$P"; then LARP="$P"; return 0; fi
  # Nerr: its folder has runtime/bin/larp.exe; Aerosine goes into runtime (laid out like larp's folder).
  if has "$P/runtime/bin" "larp*.exe"; then LARP="$P/runtime"; return 0; fi
  has "$P" "larp*.exe" || return 1
  [ "$(lower "${P##*/}")" = "bin" ] || return 1
  LARP="$(full "$P/..")"
  return 0
}
# Is $1 larp-more-better 0.9 or newer? Its larp.exe is beside larp-launcher.exe, not in bin, and only there once Native
# Setup made it (issue #570). As :is_lmb9 in install.bat.
is_lmb9() {
  [ -e "$1/larp-launcher.exe" ] && [ ! -e "$1/COPYRIGHT-GIMZZY.txt" ] || return 1
  [ -e "$1/larp_runtime.dll" ] && return 0
  has "$1/bin" "larp*.exe" && return 1
  [ -e "$1/release-manifest.json" ] || [ -e "$1/larp-manifest.json" ]
}
# larp-more-better, any version: up to 0.8 its BUILD.txt or README.md says so.
is_lmb() {
  local f
  is_lmb9 "$1" && return 0
  has "$1/bin" "larp*.exe" || return 1
  for f in "$1/BUILD.txt" "$1/bin/BUILD.txt"; do
    [ -f "$f" ] && grep -a -i -q -E '^(larp-more-better|LarpMoreBetter)' "$f" && return 0
  done
  [ -f "$1/README.md" ] && grep -a -i -q -E '^# (larp-more-better|LarpMoreBetter)' "$1/README.md"
}
# Is $1 bandaid's folder (larp built from source runs the same way)? Sets BANDAID to the folder with the program.
is_bandaid() {
  [ -n "$1" ] || return 1
  local BP
  BP="$(full "$1")"
  if [ ! -d "$BP" ]; then
    case "$(lower "$BP")" in *.exe) BP="$(dirname -- "$BP")" ;; *) return 1 ;; esac
  fi
  if has "$BP/target/release" "bandaid*.exe"; then BANDAID="$BP/target/release"; return 0; fi
  if has "$BP/release" "bandaid*.exe"; then BANDAID="$BP/release"; return 0; fi
  if has "$BP" "bandaid*.exe"; then BANDAID="$BP"; return 0; fi
  if [ -e "$BP/.larp-root" ] && has "$BP/target/release" "larp*.exe"; then BANDAID="$BP/target/release"; return 0; fi
  if has "$BP" "larp*.exe" && [ -e "$BP/../../.larp-root" ]; then BANDAID="$BP"; return 0; fi
  return 1
}
# Is $1 Vodka's folder (or vodka.exe, or a folder with bin/vodka.exe)? Sets VODKA. An older Vodka runs as larp.exe
# beside vodka-launcher.exe. Vodka Continued (vodka-continued.exe) and Tequila (tequila.exe) are forks laid out the same.
is_vodka() {
  [ -n "$1" ] || return 1
  local VP
  VP="$(full "$1")"
  if [ ! -d "$VP" ]; then
    case "$(lower "${VP##*/}")" in vodka.exe|vodka-continued.exe|tequila.exe|vodka-launcher.exe|vodka-continued-launcher.exe|tequila-launcher.exe) ;; *) return 1 ;; esac
    VP="$(dirname -- "$VP")"
  fi
  # Tequila's native version runs from its native folder, as a tequila.exe of its own; its mods are the ones beside
  # the tequila.exe above it (0.15.5).
  if [ "$(lower "${VP##*/}")" = "native" ] && has "${VP%/*}" "tequila.exe"; then VP="${VP%/*}"; fi
  if has "$VP" "vodka.exe" || has "$VP" "vodka-continued.exe" || has "$VP" "tequila.exe"; then VODKA="$VP"; return 0; fi
  if has "$VP" "larp.exe" && has "$VP" "vodka-launcher.exe"; then VODKA="$VP"; return 0; fi
  if has "$VP/bin" "vodka.exe"; then VODKA="$VP/bin"; return 0; fi
  return 1
}
# MiniXS: its mods folder is %LOCALAPPDATA%\larp\mods in the prefix it runs in. Is $1 MiniXS (the word minixs,
# MiniXS.exe or its folder, or a prefix's AppData/Local/larp or larp/mods)? Sets MINIXS_MODS when it can tell
# which, and MINIXS_EXE_DIR.
is_minixs() {
  MINIXS_EXE_DIR=""
  MINIXS_MODS=""
  [ -n "$1" ] || return 1
  local p pfx
  if [ "$(lower "$1")" = "minixs" ]; then minixs_pick; return 0; fi
  p="$(full "$1")"
  case "$(lower "${p##*/}")" in
    minixs.exe) MINIXS_EXE_DIR="$(dirname -- "$p")" ;;
    *) if [ -d "$p" ] && has "$p" "MiniXS.exe"; then MINIXS_EXE_DIR="$p"; fi ;;
  esac
  if [ -n "$MINIXS_EXE_DIR" ]; then
    pfx="$(prefix_of "$MINIXS_EXE_DIR")" && { local l; l="$(prefix_locals "$pfx" | head -n 1)"; [ -n "$l" ] && MINIXS_MODS="$l/larp/mods"; }
    [ -z "$MINIXS_MODS" ] && minixs_pick
    return 0
  fi
  case "$(lower "$p")" in
    */appdata/local/larp/mods) MINIXS_MODS="$p"; return 0 ;;
    */appdata/local/larp) MINIXS_MODS="$p/mods"; return 0 ;;
  esac
  return 1
}
# The MiniXS mods folder when it isn't named: the one MiniXS made (one prefix), the prefix MiniXS runs in now, or
# the only prefix there is.
minixs_pick() {
  MINIXS_LIST=()
  minixs_found_list
  if [ "${#MINIXS_LIST[@]}" -eq 1 ]; then MINIXS_MODS="${MINIXS_LIST[0]}"; return 0; fi
  if [ "${#MINIXS_LIST[@]}" -eq 0 ]; then
    find_prefixes
    if [ "${#PREFIXES[@]}" -eq 1 ]; then
      local l; l="$(prefix_locals "${PREFIXES[0]}" | head -n 1)"
      [ -n "$l" ] && MINIXS_MODS="$l/larp/mods"
    fi
  fi
  return 0
}
# Every MiniXS mods folder: a prefix's AppData/Local/larp/mods (MiniXS makes it; larp doesn't), and the prefix of a
# MiniXS running now.
minixs_found_list() {
  find_prefixes
  local pfx l line exe
  for pfx in "${PREFIXES[@]}"; do
    while IFS= read -r l; do
      [ -d "$l/larp/mods" ] && minixs_list_add "$(full "$l/larp/mods")"
    done < <(prefix_locals "$pfx")
  done
  while IFS= read -r line; do
    exe="${line%%|*}"; pfx="${line#*|}"
    [ "$(lower "${exe##*/}")" = "minixs.exe" ] || continue
    [ -n "$pfx" ] || pfx="$(prefix_of "$exe")" || continue
    l="$(prefix_locals "$pfx" | head -n 1)"
    [ -n "$l" ] && minixs_list_add "$(full "$l/larp/mods")"
  done < <(running_exes)
}
minixs_list_add() { local q; for q in "${MINIXS_LIST[@]}"; do [ "$q" = "$1" ] && return 0; done; MINIXS_LIST+=("$1"); }

# Which one is folder $1? Sets KIND: larp, larp-more-better, Nerr, Vodka, bandaid, larp (built from source) or MiniXS.
kind() {
  KIND="larp"
  local p
  p="$(full "$1")"
  case "$(lower "$p")" in */appdata/local/larp/mods) KIND="MiniXS"; return 0 ;; esac
  # Before Vodka: Vodka Continued is unpacked over a Vodka folder, where vodka.exe can stay behind.
  if has "$p" "vodka-continued.exe"; then KIND="Vodka Continued"; return 0; fi
  if has "$p" "tequila.exe"; then KIND="Tequila"; return 0; fi
  if has "$p" "vodka.exe"; then
    # vodka-rdna: VGLALALA's AMD fork of Vodka (the same vodka.exe, launcher and keys); its README says so
    KIND="Vodka"; [ -f "$p/README.md" ] && head -n 1 "$p/README.md" | grep -q '^# vodka-rdna' && KIND="vodka-rdna"
    return 0
  fi
  if is_lmb "$p"; then KIND="larp-more-better"; return 0; fi
  if has "$p" "bandaid*.exe"; then KIND="bandaid"; return 0; fi
  if has "$p" "larp*.exe" && [ -e "$p/../../.larp-root" ]; then KIND="larp (built from source)"; return 0; fi
  if has "$p" "larp.exe" && has "$p" "vodka-launcher.exe"; then KIND="Vodka"; return 0; fi
  if [ -e "$(full "$p/..")/Nerr Launcher.exe" ] || has "$(full "$p/..")" "Nerr?Launcher*"; then KIND="Nerr"; fi
  return 0
}

# ---- The larp-zip candidates: CAND (larp, Nerr, Vodka, bandaid folders; MiniXS mods folders) ------------------
CAND=()
add_cand() {
  [ -n "$1" ] || return 0
  local n q
  n="$(full "$1")"
  for q in "${CAND[@]}"; do [ "$q" = "$n" ] && return 0; done
  CAND+=("$n")
}
larp_running() {
  local line exe dir
  while IFS= read -r line; do
    exe="${line%%|*}"
    case "$(lower "${exe##*/}")" in larp*.exe|bandaid*.exe|nerr*.exe|vodka*.exe|tequila*.exe) ;; *) continue ;; esac
    dir="$(dirname -- "$exe")"
    if is_larp "$dir"; then add_cand "$LARP"; continue; fi
    if is_vodka "$dir"; then add_cand "$VODKA"; continue; fi
    if is_bandaid "$exe"; then add_cand "$BANDAID"; continue; fi
    # Nerr Launcher.exe: its runtime folder.
    if is_larp "$dir/runtime"; then add_cand "$LARP"; fi
  done < <(running_exes)
}
larp_remembered() {
  local M=""
  [ -f "$KS_DATA/$1" ] || return 0
  IFS= read -r M < "$KS_DATA/$1" || true
  M="${M%$'\r'}"; M="${M#\"}"; M="${M%\"}"
  [ -n "$M" ] || return 0
  is_larp "$M" && { add_cand "$LARP"; return 0; }
  is_vodka "$M" && { add_cand "$VODKA"; return 0; }
  is_bandaid "$M" && add_cand "$BANDAID"
  return 0
}
# The folder Vodka's launcher plays from (launcher-config.json: paths.larpExe), in any prefix.
vodka_launcher_config() {
  [ -n "${AEROSINE_LARP_SEARCH:-}" ] && return 0
  find_prefixes
  local pfx u f exe
  for pfx in "${PREFIXES[@]}"; do
    for u in "$pfx"/drive_c/users/*; do
     for f in "$u/AppData/Roaming/app.skuza.vodka/launcher-config.json" "$u/AppData/Roaming/app.vglalala.vodka-rdna/launcher-config.json" "$u/AppData/Roaming/app.tequila.launcher/launcher-config.json"; do
      [ -f "$f" ] || continue
      exe="$(tr -d '\r' < "$f" | sed -n 's/.*"larpExe"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
      exe="${exe//\\\\/\\}"
      [ -n "$exe" ] || continue
      exe="$(win_to_unix "$pfx" "$exe")" || continue
      is_vodka "$(dirname -- "$exe")" && add_cand "$VODKA"
     done
    done
  done
  # The launcher on Linux keeps its settings in ~/.config (Vodka Continued's in vodka, its linux/README.md).
  for f in "${XDG_CONFIG_HOME:-$HOME/.config}/vodka/launcher-config.json" "$HOME/.config/app.skuza.vodka/launcher-config.json" "$HOME/.config/app.vglalala.vodka-rdna/launcher-config.json"; do
    [ -f "$f" ] || continue
    exe="$(tr -d '\r' < "$f" | sed -n 's/.*"larpExe"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
    [ -n "$exe" ] && is_vodka "$(dirname -- "$(clean_path "$exe")")" && add_cand "$VODKA"
  done
  return 0
}
# Look for bin/larp.exe, Nerr's runtime/bin/larp.exe, Vodka's vodka.exe and bandaid's target/release/bandaid.exe:
# Desktop, Downloads, Documents, Games, your home folder, your other drives, and the prefixes' drive_c.
scan() {
  local d="$1" depth="$2" s
  [ -d "$d" ] || return 0
  if has "$d/bin" "larp*.exe" || is_lmb9 "$d"; then add_cand "$d"; fi
  if has "$d/target/release" "bandaid*.exe"; then add_cand "$d/target/release"; fi
  if [ -e "$d/.larp-root" ] && has "$d/target/release" "larp*.exe"; then add_cand "$d/target/release"; fi
  if has "$d" "bandaid*.exe"; then add_cand "$d"; fi
  if has "$d/runtime/bin" "larp*.exe"; then add_cand "$d/runtime"; fi
  is_vodka "$d" && add_cand "$VODKA"
  [ "$depth" -gt 0 ] || return 0
  for s in "$d"/*/; do
    s="${s%/}"
    [ -L "$s" ] && continue
    case "$(lower "${s##*/}")" in
      windows|"program files"|"program files (x86)"|programdata|users|appdata|proc|sys|dev|run|tmp|\
      node_modules|aerosine-backup|target|.git|.cache|.steam|.local|snap|.var|steamapps|compatdata|shadercache|\
      lost+found|'$recycle.bin'|"system volume information") continue ;;
    esac
    scan "$s" $((depth - 1))
  done
}
larp_scan() {
  local r pfx
  if [ -n "${AEROSINE_LARP_SEARCH:-}" ]; then
    local IFS=':'
    for r in $AEROSINE_LARP_SEARCH; do scan "$r" 3; done
    return 0
  fi
  for r in "$HOME/Desktop" "$HOME/Downloads" "$HOME/Documents" "$HOME/Games" "$HOME/games" "$HOME/Applications"; do
    scan "$r" 3
  done
  scan "$HOME" 1
  for r in /mnt/* /media/"$USER"/* /run/media/"$USER"/*; do scan "$r" 3; done
  find_prefixes
  for pfx in "${PREFIXES[@]}"; do scan "$pfx/drive_c" 3; done
  return 0
}
minixs_found() {
  local m
  MINIXS_LIST=()
  minixs_found_list
  for m in "${MINIXS_LIST[@]}"; do add_cand "$m"; done
}
find_larp_cands() {
  minixs_found
  larp_running
  larp_remembered installer-larp-folder.txt
  larp_remembered installer-vodka-folder.txt
  larp_remembered installer-vodka-rdna-folder.txt
  larp_remembered installer-vodka-continued-folder.txt
  larp_remembered installer-tequila-folder.txt
  vodka_launcher_config
  larp_scan
}

# ---- The VIctory / darner homes: VDC entries "V|<home>" (VIctory, foxhound, Ocean Drive) and "D|<home>" (darner)
#      in every prefix. darner's home is %LOCALAPPDATA%\darner, or the DARNER FOLDER picked in its F1 menu
#      (DARNER_HOME= in darner\folders.txt). -----------------------------------------------------------------------
VDC=()
vdc_add() { local q; for q in "${VDC[@]}"; do [ "$q" = "$1" ] && return 0; done; VDC+=("$1"); }
darner_home_in() {
  local l="$1" pfx="$2" pick=""
  if [ -f "$l/darner/folders.txt" ]; then
    pick="$(tr -d '\r' < "$l/darner/folders.txt" | sed -n 's/^[[:space:]]*DARNER_HOME=//Ip' | head -n 1)"
    pick="${pick//\"/}"
    [ -n "$pick" ] && pick="$(win_to_unix "$pfx" "$pick")" || pick=""
  fi
  [ -n "$pick" ] && [ -d "$pick" ] && { full "$pick"; return 0; }
  full "$l/darner"
}
find_vd_homes() {
  find_prefixes
  local pfx l d line exe
  for pfx in "${PREFIXES[@]}"; do
    while IFS= read -r l; do
      [ -d "$l/victory" ] && vdc_add "V|$(full "$l/victory")"
      if [ -d "$l/darner" ]; then d="$(darner_home_in "$l" "$pfx")"; [ -d "$d" ] && vdc_add "D|$d"; fi
    done < <(prefix_locals "$pfx")
  done
  # A layer running now: the home in the prefix it runs in (made the first time it runs).
  while IFS= read -r line; do
    exe="${line%%|*}"; pfx="${line#*|}"
    [ -n "$pfx" ] || pfx="$(prefix_of "$exe")" || continue
    l="$(prefix_locals "$pfx" | head -n 1)"
    [ -n "$l" ] || continue
    case "$(lower "${exe##*/}")" in
      victory*.exe|foxhound*.exe|oceandrive*.exe) vdc_add "V|$(full "$l/victory")" ;;
      darner*.exe) vdc_add "D|$(darner_home_in "$l" "$pfx")" ;;
    esac
  done < <(running_exes)
  return 0
}
vd_name() { case "$1" in V) printf 'VIctory, foxhound or Ocean Drive' ;; *) printf 'darner' ;; esac; }

# ---- A folder for the VIctory / darner zip (pasted, dragged in, or install.sh "<folder>"): where Aerosine goes.
#      VDF: ok (TARGETS set: "V|<home>", "D|<home>" or "M|<mods folder>"; DSRC for darner's script folder),
#      minixs, stop (a larp-style folder: the other zip) or again (said why) ----------------------------------------
TARGETS=()
DSRC=""
vd_folder() {
  VDF="again"
  local F FN FP pfx l w kind=""
  F="$(full "$(clean_path "$1")")"
  # A layer's mods folder that isn't there yet: it's made.
  if [ -z "$LISTMODE" ] && [ ! -e "$F" ] && [ "$(lower "${F##*/}")" = "mods" ] && [ -d "${F%/*}" ]; then mkdir -p -- "$F" 2>/dev/null; fi
  if [ ! -e "$F" ]; then say " \"$F\" doesn't exist. Check the path and try again."; return 0; fi
  [ -d "$F" ] || F="$(dirname -- "$F")"
  if is_minixs "$F"; then VDF="minixs"; return 0; fi
  # darner: the folder with darner.exe (it loads mods from its home, not from there), or its source / script folder.
  if [ -e "$F/.darner-root" ]; then DSRC="$F"; kind="D"; fi
  has "$F" "darner*.exe" && kind="D"
  has "$F/bin" "darner*.exe" && kind="D"
  if [ -z "$kind" ]; then
    for w in victory foxhound oceandrive; do has "$F" "$w*.exe" && kind="V"; done
  fi
  if [ -n "$kind" ]; then
    vd_home_for "$kind" "$F" || return 0
    say " $(vd_name "$kind"): Aerosine goes into \"$VDHOME/mods\" (it loads mods from there)."
    TARGETS+=("$kind|$VDHOME"); VDF="ok"; return 0
  fi
  FN="$(lower "${F##*/}")"; FP="$(full "$F/..")"
  # The layers' own folders, or their mods folders.
  case "$(lower "$F")" in
    */appdata/local/victory) TARGETS+=("V|$F"); VDF="ok"; return 0 ;;
    */appdata/local/victory/mods) TARGETS+=("V|$FP"); VDF="ok"; return 0 ;;
    */appdata/local/darner) TARGETS+=("D|$F"); VDF="ok"; return 0 ;;
    */appdata/local/darner/mods) TARGETS+=("D|$FP"); VDF="ok"; return 0 ;;
  esac
  # A darner home somewhere else (a DARNER FOLDER picked in darner's F1 menu): its darner-settings.txt is in it.
  if [ -f "$F/darner-settings.txt" ]; then TARGETS+=("D|$F"); VDF="ok"; return 0; fi
  if [ "$FN" = "mods" ] && [ -f "$FP/darner-settings.txt" ]; then TARGETS+=("D|$FP"); VDF="ok"; return 0; fi
  # A Wine prefix: the layers' folders in it.
  if [ -d "$F/drive_c" ]; then
    while IFS= read -r l; do
      [ -d "$l/victory" ] && TARGETS+=("V|$(full "$l/victory")")
      [ -d "$l/darner" ] && TARGETS+=("D|$(darner_home_in "$l" "$F")")
    done < <(prefix_locals "$F")
    if [ "${#TARGETS[@]}" -gt 0 ]; then VDF="ok"; return 0; fi
    say " Neither VIctory's nor darner's folder is in that Wine prefix yet: start the game once with it, then run"
    say " install.sh again (the layer makes its folder the first time it runs)."
    return 0
  fi
  # Any other mods folder: installed there as it is.
  if [ "$FN" = "mods" ]; then TARGETS+=("M|$F"); VDF="ok"; return 0; fi
  if is_larp "$F" || is_vodka "$F" || is_bandaid "$F"; then
    say " \"$F\" is larp's, Nerr's, Vodka's or bandaid's folder. Those need the other download,"
    say " Aerosine-$VER-larp.zip: extract it and run its install.sh."
    VDF="stop"; return 0
  fi
  say " \"$F\" isn't a folder this zip installs into: there's no darner.exe, victory.exe, foxhound.exe"
  say " or OceanDrive.exe in it, it isn't a Wine prefix, and it isn't a mods folder. Paste the folder you start"
  say " the game from."
  return 0
}
# The home of layer $1 (V or D) for the program in folder $2: the prefix it's in, else the only home or prefix
# there is. VDHOME.
vd_home_for() {
  local k="$1" F="$2" pfx l e homes=()
  if pfx="$(prefix_of "$F")"; then
    l="$(prefix_locals "$pfx" | head -n 1)"
    if [ -n "$l" ]; then
      if [ "$k" = "V" ]; then VDHOME="$(full "$l/victory")"; else VDHOME="$(darner_home_in "$l" "$pfx")"; fi
      return 0
    fi
  fi
  find_vd_homes
  for e in "${VDC[@]}"; do [ "${e%%|*}" = "$k" ] && homes+=("${e#*|}"); done
  if [ "${#homes[@]}" -eq 1 ]; then VDHOME="${homes[0]}"; return 0; fi
  if [ "${#homes[@]}" -eq 0 ] && [ "${#PREFIXES[@]}" -eq 1 ]; then
    l="$(prefix_locals "${PREFIXES[0]}" | head -n 1)"
    if [ -n "$l" ]; then
      if [ "$k" = "V" ]; then VDHOME="$(full "$l/victory")"; else VDHOME="$(darner_home_in "$l" "${PREFIXES[0]}")"; fi
      return 0
    fi
  fi
  say " $(vd_name "$k") loads mods from %LOCALAPPDATA% in the Wine prefix it runs in, and that can't be told from"
  say " here (no prefix, or more than one). Paste its mods folder instead, the one in your prefix, for example:"
  say "   ~/.local/share/Steam/steamapps/compatdata/<id>/pfx/drive_c/users/steamuser/AppData/Local/$( [ "$k" = V ] && printf victory || printf darner )/mods"
  say " or the prefix itself (the folder with drive_c in it). Start the game once, and running install.sh while it"
  say " runs finds the prefix by itself."
  return 1
}

# =================================================================================================================
#  The flows
# =================================================================================================================
start_menu() {
  local zipfor="VIctory, foxhound, Ocean Drive and darner"
  [ -f "$SRC/bin/xinput1_4.dll" ] && zipfor="larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, Vodka Continued, Tequila, vodka-rdna, MiniXS and bandaid"
  SAID_FOR=1
  say " This zip is for $zipfor."
  say " Close the game first. Nothing is changed until you say yes."
  say ""
  say " How do you want to install?"
  say ""
  say "   [1] Find my game for me   (recommended)"
  say "       Looks for your layer and its Wine prefix on this computer, shows you what it found and asks"
  say "       before installing. Not found? Start the game, then run this again and press 1: a layer that is"
  say "       running is found by itself."
  say ""
  say "   [2] I'll show you where my game is"
  say "       Paste the folder you start the game from (drag the folder or the .exe from your file manager"
  say "       into this terminal), or the Wine prefix. Use this if [1] can't find your game or finds the"
  say "       wrong one."
  say ""
  say "   [Q] Quit"
  say ""
  ask_key " Press 1, 2 or Q: " 12q
  case "$REPLY" in q) MODE="quit" ;; 2) MODE="paste" ;; *) MODE="auto"; say "" ;; esac
}
paste_help() {
  say ""
  say " Paste (Ctrl+Shift+V in most terminals) or drag in the folder you start the game from, or the .exe."
  say " Nothing is changed until you press Enter. An empty line quits."
  say ""
}

# ---- VIctory / darner zip -----------------------------------------------------------------------------------------
vd_flow() {
  local i e k n pick
  if [ -z "$SAID_FOR" ]; then say " This zip is for VIctory, foxhound, Ocean Drive and darner."; say ""; fi
  if [ "$MODE" = "paste" ]; then vd_paste; return; fi
  if [ -n "$WANT" ]; then
    case "$(lower "$WANT")" in
      victory|foxhound|oceandrive) vd_by_name V; return ;;
      darner) vd_by_name D; return ;;
      both) vd_by_name V D; return ;;
    esac
    # Not a name: a folder (install.sh "<folder>"), the same as pasting it.
    vd_folder "$WANT"
    case "$VDF" in
      ok) vd_go; return ;;
      minixs) minixs_given; return ;;
    esac
    say " Options: victory, darner, both, minixs, a Wine prefix, or a folder (the one you start the game from)."
    RC=1; return
  fi
  say " Looking for VIctory, foxhound, Ocean Drive and darner (in your Wine prefixes)..."
  find_vd_homes
  say ""
  n="${#VDC[@]}"
  if [ "$n" -eq 0 ]; then
    say " Couldn't find VIctory's or darner's folder in a Wine prefix yet (a layer makes it the first time it runs)."
    say " Playing under larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, Vodka Continued, Tequila, vodka-rdna or bandaid? Download the larp zip instead."
    say " Playing under MiniXS? Run:  bash install.sh minixs"
    if [ -n "$YES" ]; then RC=1; return; fi
    say " Easiest: start the game, then run install.sh again (a layer that is running is found by itself). Or:"
    vd_paste; return
  fi
  if [ "$n" -eq 1 ]; then
    e="${VDC[0]}"
    say " Found $(vd_name "${e%%|*}")'s mods folder:"
    say "   \"${e#*|}/mods\""
    if [ -z "$YES" ]; then
      ask_key " Install there? Y = yes, P = paste another folder, Q = quit: " ypq
      case "$REPLY" in q) cancelled; return ;; p) vd_paste; return ;; esac
    fi
    TARGETS=("$e"); vd_go; return
  fi
  say " Found more than one:"
  for i in "${!VDC[@]}"; do
    [ "$i" -ge 9 ] && break
    e="${VDC[$i]}"
    say "   [$((i + 1))] $(vd_name "${e%%|*}"):  \"${e#*|}/mods\""
  done
  [ "$n" -gt 9 ] && say "   ... and $((n - 9)) more ([A] installs into those too)"
  say "   [A] all of them   [P] another folder   [Q] quit"
  if [ -n "$YES" ]; then TARGETS=("${VDC[@]}"); vd_go; return; fi
  k=""; for i in "${!VDC[@]}"; do [ "$i" -lt 9 ] && k="$k$((i + 1))"; done
  ask_key " Install into which? " "${k}apq"
  pick="$REPLY"
  case "$pick" in
    q) cancelled; return ;;
    p) vd_paste; return ;;
    a) TARGETS=("${VDC[@]}") ;;
    *) TARGETS=("${VDC[$((pick - 1))]}") ;;
  esac
  vd_go
}
# install.sh victory / darner / both: that layer's home in every prefix it's in (several: asks, or all with -y).
vd_by_name() {
  local want=" $* " e i n k
  find_vd_homes
  local found=()
  for e in "${VDC[@]}"; do [[ "$want" == *" ${e%%|*} "* ]] && found+=("$e"); done
  n="${#found[@]}"
  if [ "$n" -eq 0 ]; then
    say " Couldn't find $( [ "$*" = "D" ] && printf "darner's folder" || { [ "$*" = "V" ] && printf "VIctory's folder" || printf "VIctory's or darner's folder"; } ) in a Wine prefix: start the game once with it"
    say " (it makes its folder then), or name its mods folder or the prefix:  bash install.sh \"<folder>\""
    RC=1; return
  fi
  if [ "$n" -gt 1 ] && [ -z "$YES" ]; then
    say " Found it in more than one Wine prefix:"
    for i in "${!found[@]}"; do [ "$i" -lt 9 ] && say "   [$((i + 1))] $(vd_name "${found[$i]%%|*}"):  \"${found[$i]#*|}/mods\""; done
    say "   [A] all of them   [Q] quit"
    k=""; for i in "${!found[@]}"; do [ "$i" -lt 9 ] && k="$k$((i + 1))"; done
    ask_key " Install into which? " "${k}aq"
    case "$REPLY" in q) cancelled; return ;; a) ;; *) found=("${found[$((REPLY - 1))]}") ;; esac
  fi
  TARGETS=("${found[@]}")
  vd_go
}
vd_paste() {
  local P
  while :; do
    paste_help
    say "   darner                          the folder with darner.exe in it"
    say "   VIctory, foxhound, Ocean Drive  the folder with victory.exe, foxhound.exe or OceanDrive.exe in it"
    say "   a Wine prefix                   the folder with drive_c in it (the layers' folders in it)"
    say "   a mods folder                   for example: .../drive_c/users/steamuser/AppData/Local/darner/mods"
    say ""
    ask_line " File or folder: "
    P="$(clean_path "$REPLY")"
    [ -n "$P" ] || { cancelled; return; }
    say ""
    TARGETS=()
    vd_folder "$P"
    case "$VDF" in
      ok) vd_go; return ;;
      minixs) minixs_given; return ;;
      stop) RC=1; return ;;
    esac
  done
}
vd_go() {
  local e k h
  wait_closed victory.exe foxhound.exe OceanDrive.exe darner.exe || return
  for e in "${TARGETS[@]}"; do
    k="${e%%|*}"; h="${e#*|}"
    case "$k" in
      V) REC="VIctory / foxhound / Ocean Drive|vd|$h"
         install_mods "$h/mods" "VIctory / foxhound / Ocean Drive" "$h" "F7" || return ;;
      D) REC="darner|vd|$h"
         install_mods "$h/mods" "darner" "$h" "F6 (darner keeps F7 for itself)" || return
         darner_mods "$h" "$h/Aerosine-backup/$STAMP"
         [ -n "$DSRC" ] && darner_mods "$DSRC" "$h/Aerosine-backup/$STAMP/script-folder" ;;
      M) REC="mods folder|vd|$h"
         install_mods "$h" "The mods folder you named" "$h/.." "F7 (F6 under darner)" || return ;;
    esac
  done
}

# ---- MiniXS (either zip) -----------------------------------------------------------------------------------------
minixs_given() {
  if [ -z "$MINIXS_MODS" ]; then
    MINIXS_LIST=()
    minixs_found_list
    if [ "${#MINIXS_LIST[@]}" -gt 1 ]; then
      say " MiniXS's mods folder is in more than one Wine prefix:"
      local i
      for i in "${!MINIXS_LIST[@]}"; do say "   \"${MINIXS_LIST[$i]}\""; done
      say " Name the one to use:  bash install.sh \"<that folder>\""
      RC=1; return
    fi
    say " Couldn't tell which Wine prefix MiniXS runs in. Start MiniXS once and run install.sh again while it"
    say " runs, or name its mods folder:  bash install.sh \".../drive_c/users/<you>/AppData/Local/larp/mods\""
    RC=1; return
  fi
  install_minixs "$MINIXS_MODS"
}

# ---- larp zip ---------------------------------------------------------------------------------------------------------
larp_flow() {
  local i n k pick P
  if [ -z "$SAID_FOR" ]; then say " This zip is for larp (CNF), GIMZZY's larp build, larp-amd, larp-more-better, Nerr, Vodka, Vodka Continued, Tequila, vodka-rdna, MiniXS and bandaid."; say ""; fi
  if [ "$MODE" = "paste" ]; then larp_ask; return; fi
  if [ -n "$WANT" ]; then
    P="$(clean_path "$WANT")"
    [ -f "$P" ] && P="$(dirname -- "$P")"
    if is_larp "$P"; then install_any "$LARP"; return; fi
    if is_vodka "$P"; then install_any "$VODKA"; return; fi
    if is_bandaid "$P"; then install_any "$BANDAID"; return; fi
    say " \"$P\" isn't larp's, Vodka's or bandaid's folder: there's no bin/larp.exe (runtime/bin/larp.exe"
    say " for Nerr), vodka.exe or target/release/bandaid.exe in it. For MiniXS, run:  bash install.sh minixs"
    say " larp-more-better: its folder is the one with larp-launcher.exe."
    RC=1; return
  fi
  # Extracted into larp's or Vodka's folder, or into a folder inside it?
  if is_larp "$SRC" || is_larp "$SRC/.."; then larp_confirm "$LARP" "This zip was extracted into"; return; fi
  if is_vodka "$SRC" || is_vodka "$SRC/.."; then larp_confirm "$VODKA" "This zip was extracted into"; return; fi
  say " Looking for larp, Nerr, Vodka, Vodka Continued, Tequila, vodka-rdna, MiniXS and bandaid..."
  find_larp_cands
  say ""
  n="${#CAND[@]}"
  if [ "$n" -eq 0 ]; then
    say " Couldn't find larp's, Nerr's, Vodka's, MiniXS's or bandaid's folder by itself."
    if [ -n "$YES" ]; then RC=1; return; fi
    say " Easiest: start the game, then run install.sh again and press 1 (a layer that is running is found"
    say " by itself). Or show it where your game is:"
    larp_ask; return
  fi
  if [ "$n" -eq 1 ]; then larp_confirm "${CAND[0]}" "Found"; return; fi
  say " Found more than one:"
  for i in "${!CAND[@]}"; do
    [ "$i" -ge 9 ] && break
    kind "${CAND[$i]}"
    say "   [$((i + 1))] $KIND: \"${CAND[$i]}\""
  done
  if [ -n "$YES" ]; then
    say " Name the folder to use:  bash install.sh -y \"/path/to/larp\"   (or Nerr's, or Vodka's)"
    RC=1; return
  fi
  [ "$n" -gt 9 ] && say "   ... and $((n - 9)) more ([A] installs into those too; [O] to name one)"
  say "   [A] all of them   [O] another folder   [Q] quit"
  k=""; for i in "${!CAND[@]}"; do [ "$i" -lt 9 ] && k="$k$((i + 1))"; done
  ask_key " Install into which? " "${k}aoq"
  pick="$REPLY"
  case "$pick" in
    q) cancelled; return ;;
    o) larp_ask; return ;;
    a) for P in "${CAND[@]}"; do install_any "$P" || return; done; return ;;
  esac
  install_any "${CAND[$((pick - 1))]}"
}
larp_confirm() {
  kind "$1"
  say " $2 $KIND's folder:"
  say "   \"$1\""
  if [ -z "$YES" ]; then
    ask_key " Install there? Y = yes, N = another folder, Q = quit: " ynq
    case "$REPLY" in q) cancelled; return ;; n) larp_ask; return ;; esac
  fi
  install_any "$1"
}
larp_ask() {
  local P
  while :; do
    paste_help
    say "   larp, GIMZZY's build, larp-amd   the folder with a \"bin\" folder and series-x.cmd (play.cmd in"
    say "                                    GIMZZY's build), or larp's Linux package folder"
    say "   larp-more-better                 the folder with larp-launcher.exe"
    say "   Nerr                             the Nerr folder (with Nerr Launcher.exe)"
    say "   Vodka                            the folder with vodka.exe and vodka-launcher.exe"
    say "   MiniXS                           the folder with MiniXS.exe, or just type: minixs"
    say "   bandaid                          its folder (the one with series-x.cmd and target)"
    say ""
    ask_line " File or folder: "
    P="$(clean_path "$REPLY")"
    [ -n "$P" ] || { cancelled; return; }
    say ""
    if is_minixs "$P"; then minixs_given; return; fi
    [ -f "$P" ] && P="$(dirname -- "$P")"
    if is_larp "$P"; then install_any "$LARP"; return; fi
    if is_vodka "$P"; then install_any "$VODKA"; return; fi
    if is_bandaid "$P"; then install_any "$BANDAID"; return; fi
    # A darner or VIctory folder: the other zip.
    if has "$P" "darner*.exe" || has "$P" "victory*.exe" || has "$P" "foxhound*.exe" || has "$P" "oceandrive*.exe"; then
      say " That's darner's, VIctory's, foxhound's or Ocean Drive's folder. Those need the other download,"
      say " Aerosine-$VER-victory-darner.zip: extract it and run its install.sh."
      RC=1; return
    fi
    say " There's no bin/larp.exe (runtime/bin/larp.exe for Nerr), vodka.exe, MiniXS.exe or"
    say " target/release/bandaid.exe in \"$P\", and it isn't larp-more-better's folder (with larp-launcher.exe)."
    say " Paste the folder you start the game from."
  done
}
# Install into one folder is_larp, is_vodka, is_bandaid or the MiniXS search found.
install_any() {
  # 0.14.2 (#359): the Americas Launcher plays its own copy of Vodka, which Aerosine doesn't load under.
  case "$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')" in
    */americaslauncher/*)
      say ""
      say " This is the Americas Launcher's own copy of Vodka:"
      say "   \"$1\""
      say " Aerosine doesn't load when the game is started from the Americas Launcher: no menu and no ViceHook.log."
      say " Play with Vodka's own launcher (vodka-launcher.exe, from Vodka's download) and install into that Vodka's"
      say " folder instead."
      if [ -z "$YES" ]; then
        ask_key " Install here anyway? Y = yes, N = no: " yn
        case "$REPLY" in n|q) cancelled; return ;; esac
      fi
      ;;
  esac
  kind "$1"
  case "$KIND" in
    Vodka|vodka-rdna|"Vodka Continued"|Tequila) install_vodka "$1" ;;
    MiniXS) MINIXS_EXE_DIR=""; install_minixs "$1" ;;
    bandaid|"larp (built from source)") install_bandaid "$1" ;;
    larp-more-better) install_lmb "$1" ;;
    *) install_larp "$1" ;;
  esac
}

cancelled() { say ""; say " Cancelled. Nothing was changed."; MODE="quit"; }

# =================================================================================================================
#  For update.sh: --list (every copy of Aerosine on this computer) and --which "<folder>" (the copy a folder means).
#  Nothing is changed. One line per copy.
# =================================================================================================================
LIST=()
list_add() { LIST+=("$1|$2|$3|$4"); }
asi_version() {
  local v
  v="$(LC_ALL=C grep -a -o -E 'AEROSINE-VERSION:[0-9A-Za-z.+-]+:' -- "$1" 2>/dev/null | head -n 1)"
  if [ -n "$v" ]; then v="${v#AEROSINE-VERSION:}"; printf '%s' "${v%:}"; return; fi
  v="$(LC_ALL=C tr '\000' '\n' < "$1" 2>/dev/null | LC_ALL=C grep -a -x -E 'v[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z]+[0-9]*)?' | head -n 1)"
  if [ -n "$v" ]; then printf '%s' "${v#v}"; return; fi
  local t
  t="$(dirname -- "$1")/Aerosine/version.txt"
  if [ -f "$t" ]; then IFS= read -r v < "$t"; v="${v%$'\r'}"; v="${v//[[:space:]]/}"; [ -n "$v" ] && { printf '%s' "$v"; return; }; fi
  printf '?'
}
list_print() {
  local which="$1" r m v seen=" " a
  local -a rows=("${LIST[@]}")
  if [ -z "$which" ] && [ -f "$KS_DATA/installs.txt" ]; then
    while IFS= read -r r; do r="${r%$'\r'}"; [ -n "$r" ] && rows+=("$r"); done < "$KS_DATA/installs.txt"
  fi
  for r in "${rows[@]}"; do
    IFS='|' read -r -a a <<< "$r"
    [ "${#a[@]}" -eq 4 ] || continue
    [ -n "${a[3]// /}" ] || continue
    m="$(full "${a[3]}")"
    [[ "$seen" == *" $m "* ]] && continue
    seen="$seen$m "
    if [ -f "$m/Aerosine.asi" ]; then v="$(asi_version "$m/Aerosine.asi")"
    elif [ -n "$which" ]; then v="-"
    else continue
    fi
    say "AEROSINE-INSTALL|${a[0]}|${a[1]}|${a[2]}|$m|$v"
  done
}
do_list() {
  local e P m
  if [ "$LISTMODE" = "which" ]; then
    [ -n "$WANT" ] || return 1
    P="$(clean_path "$WANT")"
    case "$(lower "$P")" in
      victory|foxhound|oceandrive|darner|both)
        find_vd_homes
        for e in "${VDC[@]}"; do
          case "$(lower "$P")::${e%%|*}" in
            darner::D|both::D) list_add darner vd "${e#*|}" "${e#*|}/mods" ;;
            darner::V) ;;
            *::V) list_add "VIctory / foxhound / Ocean Drive" vd "${e#*|}" "${e#*|}/mods" ;;
          esac
        done
        list_print which; return 0 ;;
    esac
    if is_minixs "$P"; then
      [ -n "$MINIXS_MODS" ] && list_add MiniXS any "$MINIXS_MODS" "$MINIXS_MODS"
      list_print which; return 0
    fi
    m="$P"
    [ "$(lower "${m##*/}")" = "mods" ] && m="$(dirname -- "$m")"
    if is_larp "$m" || is_larp "$P"; then kind "$LARP"; list_add "$KIND" larp "$LARP" "$LARP/mods"; list_print which; return 0; fi
    if is_vodka "$m" || is_vodka "$P"; then kind "$VODKA"; list_add "$KIND" larp "$VODKA" "$VODKA/mods"; list_print which; return 0; fi
    if is_bandaid "$m" || is_bandaid "$P"; then kind "$BANDAID"; list_add "$KIND" larp "$BANDAID" "$BANDAID/mods"; list_print which; return 0; fi
    TARGETS=()
    vd_folder "$P" > /dev/null
    [ "$VDF" = "ok" ] || return 1
    for e in "${TARGETS[@]}"; do
      case "${e%%|*}" in
        V) list_add "VIctory / foxhound / Ocean Drive" vd "${e#*|}" "${e#*|}/mods" ;;
        D) list_add darner vd "${e#*|}" "${e#*|}/mods" ;;
        M) list_add "mods folder" vd "${e#*|}" "${e#*|}" ;;
      esac
    done
    list_print which; return 0
  fi
  find_larp_cands
  find_vd_homes
  for e in "${VDC[@]}"; do
    case "${e%%|*}" in
      V) list_add "VIctory / foxhound / Ocean Drive" vd "${e#*|}" "${e#*|}/mods" ;;
      D) list_add darner vd "${e#*|}" "${e#*|}/mods" ;;
    esac
  done
  for P in "${CAND[@]}"; do
    kind "$P"
    if [ "$KIND" = "MiniXS" ]; then list_add MiniXS any "$P" "$P"; else list_add "$KIND" larp "$P" "$P/mods"; fi
  done
  list_print ""
  return 0
}

# =================================================================================================================
#  Main
# =================================================================================================================
while [ $# -gt 0 ]; do
  case "$(lower "$1")" in
    -y|--yes|/y) YES=1 ;;
    --nopause|-nopause|/nopause) ;;
    --list|-list|/list) LISTMODE="list" ;;
    --which|-which|/which) LISTMODE="which" ;;
    -h|--help)
      sed -n '2,/^# ====/p' "${BASH_SOURCE[0]}" | sed '$d; s/^#  \{0,1\}//'
      exit 0 ;;
    *) WANT="$1" ;;
  esac
  shift
done

if [ -n "$LISTMODE" ]; then
  do_list
  exit $?
fi

say ""
HEAD="Aerosine $VER installer (Linux)"
say " $HEAD"
say " ${HEAD//?/=}"
say ""

# The copy of this file in the Aerosine folder (Aerosine/updater) is update.sh's, to find Aerosine's copies.
if [ "$(lower "${SRC##*/}")" = "updater" ] && [ -f "$SRC/../update.sh" ]; then
  say " This copy of install.sh is the one update.sh uses to find Aerosine on this computer."
  say " To update Aerosine, run update.sh in the Aerosine folder (one folder up). To install, run"
  say " install.sh from the extracted zip."
  exit 1
fi
if [ ! -f "$SRC/mods/Aerosine.asi" ] || [ ! -f "$SRC/mods/ViceHook.dll" ] || [ ! -d "$SRC/mods/Aerosine" ]; then
  say " The Aerosine files aren't next to install.sh."
  say " Extract the whole zip first, then run install.sh from the extracted folder:"
  say "   unzip Aerosine-*.zip -d Aerosine-zip && cd Aerosine-zip && bash install.sh"
  exit 1
fi

# A name for this install's backup folder. Sortable, so only the newest 3 are kept.
STAMP="$(date +%Y-%m-%d_%H%M%S)"
MINIXS_MODS=""
MINIXS_EXE_DIR=""

if [ -n "$WANT" ] && is_minixs "$WANT"; then
  minixs_given
elif [ ! -f "$SRC/bin/xinput1_4.dll" ] && [ -d "$SRC/sdl3" ]; then
  # 0.15.0 (#408): the larp zip without its loader said it was for VIctory and darner. Only the larp zip has sdl3/.
  say " This zip is for larp (CNF), Vodka and the other larp builds, but a file is missing from it:"
  say "   bin/xinput1_4.dll   (it starts Aerosine with the game)"
  say ""
  say " Nothing was installed. The file may have been moved, or removed by an antivirus. Extract the whole zip"
  say " again, look if the file is in the bin folder, then run install.sh from there."
  say " Only trust a zip from github.com/Aseoriy/Aerosine."
  exit 1
else
  if [ -z "$WANT" ] && [ -z "$YES" ]; then start_menu; fi
  if [ "$MODE" != "quit" ]; then
    if [ -f "$SRC/bin/xinput1_4.dll" ]; then larp_flow; else vd_flow; fi
  fi
fi

# ---- The end -------------------------------------------------------------------------------------------------------
say ""
if [ "$MODE" = "quit" ] && [ "$RC" -eq 0 ] && [ "$NDONE" -eq 0 ]; then
  exit 0
fi
if [ "$RC" -ne 0 ]; then
  if [ "$NDONE" -gt 0 ] || [ -n "$BK" ]; then
    say " The install stopped. Files changed so far were saved in the Aerosine-backup folder named above."
  fi
  say " INSTALL.txt shows how to install by hand (its Linux section). Help: https://github.com/Aseoriy/Aerosine/issues"
  exit 1
fi
if [ "$NDONE" -eq 0 ]; then
  say " Nothing was installed."
  exit 0
fi
say " Done: Aerosine $VER is installed."
[ "$NMOVED" -gt 0 ] && say " Extra copies moved out so nothing runs twice: $NMOVED (they're in the Aerosine-backup folder)."
[ -n "$NOTE_SRC" ] && say " You extracted the zip into the mods folder. Nothing loads from it there: you can delete \"$SRC\" now."
say " Start the game: a message says \"Aerosine ... ready\". Controls and help: INSTALL.txt, https://github.com/Aseoriy/Aerosine"
say " Menu black or not showing on Linux? INSTALL.txt's Linux section has the fixes (borderless, Gamescope)."
[ -n "$FIRST_T" ] && [ -f "$FIRST_T/Aerosine/update.sh" ] && say " To update later, run:  bash \"$FIRST_T/Aerosine/update.sh\""
exit 0
